#pragma once

/// \file tile_page_fence.hpp
/// **Fence de páginas por frame**: pinea las páginas usadas por un plan y las
/// libera al terminar, para que el LRU no reutilice slots durante un Blit o un
/// frame. Es un contador de pins de `TilePageCache`; no reserva memoria.

#include <eng/core/types/ptr.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/map/tile_pages.hpp>

namespace eng::map {

class TilePageFence {
public:
	static constexpr u16 kCapacity = TilePageCache::kMaxPages;

	constexpr explicit TilePageFence(TilePageCache& cache) noexcept : m_cache(cache) {}

	/// Pinea `page` una vez en este fence; es idempotente.
	/// \param page página lógica.
	/// \return `false` si no existe o no cabe en el fence.
	[[nodiscard]] bool pin(u16 page) noexcept {
		if (!m_cache.valid() || page >= m_cache->page_count()) return false;
		for (u16 i = 0u; i < m_count; ++i) {
			if (m_pages[i] == page) return true;
		}
		if (m_count >= kCapacity) return false;
		if (!m_cache->pin(page)) return false;
		m_pages[m_count++] = page;
		return true;
	}

	/// Libera todos los pins tomados por este fence.
	void release() noexcept {
		if (!m_cache.valid()) return;
		for (u16 i = 0u; i < m_count; ++i) m_cache->unpin(m_pages[i]);
		m_count = 0u;
	}

	[[nodiscard]] constexpr u16 count() const noexcept { return m_count; }
	/// `true` si `page` está pinneada por este fence.
	[[nodiscard]] constexpr bool holds(u16 page) const noexcept {
		for (u16 i = 0u; i < m_count; ++i) if (m_pages[i] == page) return true;
		return false;
	}

private:
	eng::Ref<TilePageCache> m_cache {};
	eng::util::Array<u16, kCapacity> m_pages {};
	u16 m_count = 0u;
};

} // namespace eng::map
