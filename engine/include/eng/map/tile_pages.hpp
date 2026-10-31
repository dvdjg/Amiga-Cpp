#pragma once

/// \file tile_pages.hpp
/// **Páginas residentes de tiles y pin lógico** para un `MapBundle` v2.
///
/// El banco de tiles sigue siendo único y residente en este corte; la página
/// agrupa `PageTiles` tiles consecutivos para que el futuro `TilePageCache` con
/// LRU/streaming use la misma identidad (`PageId`, `tile_in_page`) sin cambiar
/// las celdas ni el catálogo. Pin es un contador por página: mientras sea > 0,
/// una implementación con desalojo no puede liberar sus datos DMA.
///
/// No reserva memoria ni hace E/S.

#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>

namespace eng::map {

/// Estado lógico de una página residente.
enum class TilePageState : u8 { Missing = 0u, Pending = 1u, Ready = 2u };

/// Vista de páginas residentes: pura aritmética sobre el índice global de tile.
class TilePageCache {
public:
	/// Máximo de páginas cubierto por la máscara de pin (16 × 32 bits).
	static constexpr u16 kMaxPages = 512u;
	/// Tamaño de página por defecto; el cooker puede alinear grupos de tiles.
	static constexpr u16 kDefaultPageTiles = 128u;

	constexpr TilePageCache() noexcept = default;

	/// Configura la partición para un banco de `tile_count` tiles.
	/// \param tile_count  numero de tiles del banco (0 = vacío).
	/// \param page_tiles  tiles por página; 0 se corrige a `kDefaultPageTiles`.
	constexpr void configure(u16 tile_count, u16 page_tiles = kDefaultPageTiles) noexcept {
		m_page_tiles = page_tiles == 0u ? kDefaultPageTiles : page_tiles;
		m_tile_count = tile_count;
		m_page_count = static_cast<u16>((tile_count + m_page_tiles - 1u) / m_page_tiles);
		if (m_page_count > kMaxPages) m_page_count = kMaxPages;
		m_pins.fill(0u);
		m_states.fill(TilePageState::Missing);
		m_stamps.fill(0u);
		m_clock = 0u;
		for (u16 p = 0u; p < m_page_count; ++p) {
			m_states[p] = TilePageState::Ready;
			m_stamps[p] = ++m_clock;
		}
	}

	[[nodiscard]] constexpr bool valid() const noexcept { return m_tile_count != 0u && m_page_tiles != 0u; }
	[[nodiscard]] constexpr u16 page_count() const noexcept { return m_page_count; }
	[[nodiscard]] constexpr u16 page_tiles() const noexcept { return m_page_tiles; }
	[[nodiscard]] constexpr u16 tile_count() const noexcept { return m_tile_count; }

	/// Página de un tile global; `kMaxPages` si no está cubierto.
	[[nodiscard]] constexpr u16 page_of(u16 tile) const noexcept {
		if (!valid() || tile >= m_tile_count) return kMaxPages;
		return static_cast<u16>(tile / m_page_tiles);
	}
	/// Tile global de `slot` dentro de `page`; `0xffff` si no existe.
	[[nodiscard]] constexpr u16 tile_at(u16 page, u16 slot) const noexcept {
		if (page >= m_page_count || slot >= m_page_tiles) return 0xffffu;
		const u32 tile = static_cast<u32>(page) * m_page_tiles + slot;
		return tile < m_tile_count ? static_cast<u16>(tile) : 0xffffu;
	}
	/// Estado actual de una página; `Missing` si el índice no existe.
	[[nodiscard]] constexpr TilePageState state(u16 page) const noexcept {
		return page < m_page_count ? m_states[page] : TilePageState::Missing;
	}
	/// `true` si la página está lista para DMA.
	[[nodiscard]] constexpr bool ready(u16 page) const noexcept {
		return state(page) == TilePageState::Ready;
	}
	/// Marca una página como pendiente de carga; no bloquea.
	/// \param page índice de página.
	/// \return `false` si la página no existe.
	constexpr bool request(u16 page) noexcept {
		if (page >= m_page_count) return false;
		if (m_states[page] == TilePageState::Missing) m_states[page] = TilePageState::Pending;
		return true;
	}
	/// Completa una carga pendiente y actualiza el sello LRU.
	/// \param page índice de página.
	constexpr void complete(u16 page) noexcept {
		if (page >= m_page_count) return;
		m_states[page] = TilePageState::Ready;
		m_stamps[page] = ++m_clock;
	}
	/// Marca uso reciente de una página lista.
	/// \param page índice de página.
	constexpr void touch(u16 page) noexcept {
		if (page < m_page_count && m_states[page] == TilePageState::Ready) m_stamps[page] = ++m_clock;
	}
	/// Desaloja una página si no está pinneada.
	/// \param page índice de página.
	/// \return `true` si quedó `Missing`.
	constexpr bool evict(u16 page) noexcept {
		if (page >= m_page_count || pinned(page)) return false;
		m_states[page] = TilePageState::Missing;
		return true;
	}
	/// Desaloja la página lista y no pinneada con sello LRU más antiguo.
	/// \return página desalojada o `kMaxPages` si no hay candidata.
	constexpr u16 evict_lru() noexcept {
		u16 victim = kMaxPages;
		u32 oldest = 0xffffffffu;
		for (u16 p = 0u; p < m_page_count; ++p) {
			if (m_states[p] != TilePageState::Ready || pinned(p)) continue;
			if (m_stamps[p] < oldest) { oldest = m_stamps[p]; victim = p; }
		}
		if (victim != kMaxPages) (void)evict(victim);
		return victim;
	}

	/// Incrementa el pin lógico de una página.
	/// \return `false` si la página no existe.
	constexpr bool pin(u16 page) noexcept {
		if (page >= m_page_count) return false;
		if (m_pins[page] != 0xffu) ++m_pins[page];
		return true;
	}
	/// Decrementa el pin lógico de una página (nunca lo deja negativo).
	constexpr void unpin(u16 page) noexcept {
		if (page >= m_page_count) return;
		if (m_pins[page] != 0u) --m_pins[page];
	}
	[[nodiscard]] constexpr bool pinned(u16 page) const noexcept {
		return page < m_page_count && m_pins[page] != 0u;
	}
	[[nodiscard]] constexpr u16 pinned_count() const noexcept {
		u16 n = 0u;
		for (u16 p = 0u; p < m_page_count; ++p) {
			if (pinned(p)) ++n;
		}
		return n;
	}

private:
	u16 m_tile_count = 0u; ///< tiles del banco; 0 = caché vacía.
	u16 m_page_tiles = kDefaultPageTiles; ///< tiles por página; nunca 0.
	u16 m_page_count = 0u; ///< páginas válidas calculadas en `configure`.
	eng::util::Array<u8, kMaxPages> m_pins {}; ///< pins por página; satura en 255, nunca negativo.
	eng::util::Array<TilePageState, kMaxPages> m_states {}; ///< Missing/Pending/Ready por página.
	eng::util::Array<u32, kMaxPages> m_stamps {}; ///< sello LRU incremental por página.
	u32 m_clock = 0u; ///< contador monotónico para `m_stamps`.
};

} // namespace eng::map
