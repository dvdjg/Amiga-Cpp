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
	/// Una página residente siempre está lista; el flag reserva el contrato de streaming.
	[[nodiscard]] constexpr bool ready(u16 page) const noexcept { return page < m_page_count; }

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
};

} // namespace eng::map
