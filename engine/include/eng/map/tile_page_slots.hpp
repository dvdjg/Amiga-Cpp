#pragma once

/// \file tile_page_slots.hpp
/// **Slots físicos de páginas de tiles** para streaming: separa la identidad
/// lógica (`PageId`) del slot del banco DMA. La caché lógica decide
/// Missing/Pending/Ready; esta clase decide qué página ocupa cada slot y qué
/// generación tiene, sin reservar memoria.

#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/map/tile_pages.hpp>

namespace eng::map {

class TilePageSlots {
public:
	static constexpr u16 kMaxSlots = 16u;
	static constexpr u16 kNoSlot = 0xffffu;

	/// Configura el banco de slots.
	/// \param page_count páginas lógicas.
	/// \param slot_count slots físicos (se recorta a `kMaxSlots`).
	/// \param page_tiles tiles por página para precalcular la base de cada página
	///        (`slot * page_tiles`); 0 se trata como 1 para vistas sin paginar.
	constexpr void configure(u16 page_count, u16 slot_count, u16 page_tiles = 0u) noexcept {
		m_page_count = page_count;
		m_slot_count = slot_count < kMaxSlots ? slot_count : kMaxSlots;
		m_page_tiles = page_tiles == 0u ? 1u : page_tiles;
		m_slot_page.fill(kNoSlot);
		m_page_slot.fill(kNoSlot);
		m_page_base.fill(kNoSlot);
		m_generation.fill(0u);
		m_stamp.fill(0u);
		m_clock = 0u;
		m_evictions = 0u;
		m_assignments = 0u;
		m_last_evicted = kNoSlot;
		m_last_touched = kNoSlot;
	}

	[[nodiscard]] constexpr u16 page_count() const noexcept { return m_page_count; }
	[[nodiscard]] constexpr u16 slot_count() const noexcept { return m_slot_count; }
	/// Desalojos LRU realizados al reutilizar un slot (la página víctima pasa a `Missing`).
	[[nodiscard]] constexpr eng::u32 evictions() const noexcept { return m_evictions; }
	/// Asignaciones de slot nuevas (incluye reutilizaciones con desalojo LRU).
	[[nodiscard]] constexpr eng::u32 assignments() const noexcept { return m_assignments; }
	/// Víctima del último `assign` (válida tras un desalojo LRU; `kNoSlot` si no lo hubo).
	[[nodiscard]] constexpr u16 last_evicted() const noexcept { return m_last_evicted; }

	/// Slot de `page`; `kNoSlot` si no está residente en un slot.
	[[nodiscard]] constexpr u16 slot_of(u16 page) const noexcept {
		return page < m_page_count ? m_page_slot[page] : kNoSlot;
	}
	/// Base del tile físico de `page` en el banco de slots (`slot * page_tiles`);
	/// `kNoSlot` si la página no está residente. Evita la multiplicación por tile en el scroll.
	[[nodiscard]] constexpr u16 page_base(u16 page) const noexcept {
		return page < m_page_count ? m_page_base[page] : kNoSlot;
	}
	/// Página que ocupa `slot`; `kNoSlot` si está libre.
	[[nodiscard]] constexpr u16 page_of_slot(u16 slot) const noexcept {
		return slot < m_slot_count ? m_slot_page[slot] : kNoSlot;
	}
	/// Generación de `page`; cambia al asignar o liberar el slot.
	[[nodiscard]] constexpr u32 generation(u16 page) const noexcept {
		return page < m_page_count ? m_generation[page] : 0u;
	}

	/// Asigna un slot libre o reutiliza el LRU no pinneado.
	/// \param cache estados/pin de las páginas.
	/// \param page página lógica.
	/// \return slot asignado, o `kNoSlot` si no hay candidato.
	[[nodiscard]] u16 assign(TilePageCache& cache, u16 page) noexcept {
		m_last_evicted = kNoSlot;
		if (page >= m_page_count || page >= cache.page_count() || m_slot_count == 0u) {
			return kNoSlot;
		}
		if (m_page_slot[page] != kNoSlot) {
			touch(page);
			return m_page_slot[page];
		}
		u16 slot = free_slot();
		if (slot == kNoSlot) {
			u16 victim_slot = kNoSlot;
			u32 oldest = 0xffffffffu;
			for (u16 s = 0u; s < m_slot_count; ++s) {
				const u16 victim_page = m_slot_page[s];
				if (victim_page == kNoSlot || cache.pinned(victim_page) ||
				    !cache.ready(victim_page)) continue;
				if (m_stamp[s] < oldest) {
					oldest = m_stamp[s];
					victim_slot = s;
				}
			}
			if (victim_slot == kNoSlot) return kNoSlot;
			const u16 victim_page = m_slot_page[victim_slot];
			release(victim_page);
			// La víctima sale del banco DMA y de la caché lógica: si sólo se liberara el slot,
			// `cache.ready(victima)` seguiría a true y el prefetcher no podría recargarla.
			(void)cache.evict(victim_page);
			m_last_evicted = victim_page;
			++m_evictions;
			slot = victim_slot;
		}
		m_page_slot[page] = slot;
		m_slot_page[slot] = page;
		m_page_base[page] = slot * m_page_tiles;
		++m_generation[page];
		++m_assignments;
		m_last_touched = kNoSlot;
		touch(page);
		return slot;
	}

	/// Libera el slot de `page`.
	void release(u16 page) noexcept {
		if (page >= m_page_count) return;
		const u16 slot = m_page_slot[page];
		if (slot == kNoSlot) return;
		m_slot_page[slot] = kNoSlot;
		m_page_slot[page] = kNoSlot;
		m_page_base[page] = kNoSlot;
		if (m_last_touched == slot) m_last_touched = kNoSlot;
		++m_generation[page];
	}

	/// Marca uso reciente de la página para la política LRU. Las visitas consecutivas al
	/// mismo slot no reescriben el sello: en el scroll hay muchas consultas por frame a la
	/// misma página y la escritura repetida costaba miles de ciclos.
	[[gnu::always_inline]] void touch(u16 page) noexcept {
		if (page >= m_page_count) return;
		const u16 slot = m_page_slot[page];
		if (slot == kNoSlot || slot == m_last_touched) return;
		m_last_touched = slot;
		m_stamp[slot] = ++m_clock;
	}

private:
	/// Primer slot libre, o `kNoSlot`.
	[[nodiscard]] constexpr u16 free_slot() const noexcept {
		for (u16 s = 0u; s < m_slot_count; ++s) {
			if (m_slot_page[s] == kNoSlot) return s;
		}
		return kNoSlot;
	}

	u16 m_page_count = 0u;
	u16 m_slot_count = 0u;
	u16 m_page_tiles = 1u; ///< tiles por página (base precalculada por página).
	eng::util::Array<u16, kMaxSlots> m_slot_page {}; ///< page por slot.
	eng::util::Array<u16, TilePageCache::kMaxPages> m_page_slot {}; ///< slot por page.
	eng::util::Array<u16, TilePageCache::kMaxPages> m_page_base {}; ///< slot*page_tiles por page.
	eng::util::Array<u32, TilePageCache::kMaxPages> m_generation {}; ///< generación por page.
	eng::util::Array<u32, kMaxSlots> m_stamp {}; ///< LRU por slot.
	u32 m_clock = 0u;
	eng::u32 m_evictions = 0u; ///< desalojos LRU acumulados desde `configure`.
	eng::u32 m_assignments = 0u; ///< asignaciones de slot acumuladas desde `configure`.
	u16 m_last_evicted = kNoSlot; ///< víctima del último `assign`.
	u16 m_last_touched = kNoSlot; ///< último slot marcado para evitar sellos redundantes.
};

} // namespace eng::map
