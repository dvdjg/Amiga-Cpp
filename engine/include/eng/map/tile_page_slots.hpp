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
	constexpr void configure(u16 page_count, u16 slot_count) noexcept {
		m_page_count = page_count;
		m_slot_count = slot_count < kMaxSlots ? slot_count : kMaxSlots;
		m_slot_page.fill(kNoSlot);
		m_page_slot.fill(kNoSlot);
		m_generation.fill(0u);
		m_stamp.fill(0u);
		m_clock = 0u;
	}

	[[nodiscard]] constexpr u16 page_count() const noexcept { return m_page_count; }
	[[nodiscard]] constexpr u16 slot_count() const noexcept { return m_slot_count; }

	/// Slot de `page`; `kNoSlot` si no está residente en un slot.
	[[nodiscard]] constexpr u16 slot_of(u16 page) const noexcept {
		return page < m_page_count ? m_page_slot[page] : kNoSlot;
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
			release(m_slot_page[victim_slot]);
			slot = victim_slot;
		}
		m_page_slot[page] = slot;
		m_slot_page[slot] = page;
		++m_generation[page];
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
		++m_generation[page];
	}

	/// Marca uso reciente de la página para la política LRU.
	void touch(u16 page) noexcept {
		if (page >= m_page_count) return;
		const u16 slot = m_page_slot[page];
		if (slot != kNoSlot) m_stamp[slot] = ++m_clock;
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
	eng::util::Array<u16, kMaxSlots> m_slot_page {}; ///< page por slot.
	eng::util::Array<u16, TilePageCache::kMaxPages> m_page_slot {}; ///< slot por page.
	eng::util::Array<u32, TilePageCache::kMaxPages> m_generation {}; ///< generación por page.
	eng::util::Array<u32, kMaxSlots> m_stamp {}; ///< LRU por slot.
	u32 m_clock = 0u;
};

} // namespace eng::map
