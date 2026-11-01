#pragma once

/// \file tile_page_prefetcher.hpp
/// **Prefetch cooperativo RAM → Chip** de páginas de tiles. La fuente es un
/// `Span` de bytes residente (Fast/Slow/Chip) y el destino una vista Chip; no
/// hace E/S ni bloquea el frame. El juego llama `request()` al acercarse a una
/// zona y reparte `step(max_words)` entre varios frames/VBlanks.
///
/// No es paralelismo real: el 68000 copia y el Blitter puede sustituir la copia
/// en un backend futuro. Lo importante es que la página no se pide al disquete
/// en el frame en que se necesita.

#include <eng/core/types/domains.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/map/tile_pages.hpp>

namespace eng::map {

class TilePagePrefetcher {
public:
	static constexpr u16 kQueueCapacity = 8u;

	/// Configura la cola y el banco destino.
	/// \\param cache caché lógica de páginas; debe sobrevivir al prefetcher.
	/// \\param destination banco Chip del banco de tiles.
	/// \\param page_bytes bytes por página (par).
	/// \\param source páginas fuente en RAM.
	/// \\param source_page_stride bytes entre páginas fuente; 0 = `page_bytes`.
	void configure(TilePageCache& cache, eng::ChipView<eng::PatternTag> destination,
		       u16 page_bytes, eng::Span<const u8> source,
		       u32 source_page_stride = 0u) noexcept {
		m_cache = cache;
		m_destination = destination;
		m_source = source;
		m_page_bytes = page_bytes;
		m_source_stride = source_page_stride == 0u ? page_bytes : source_page_stride;
		m_head = 0u;
		m_count = 0u;
		m_active = false;
		m_active_page = 0u;
		m_progress = 0u;
	}

	/// Encola una página no residente. No copia todavía.
	[[nodiscard]] bool request(u16 page) noexcept {
		if (!m_cache.valid() || page >= m_cache->page_count() || m_cache->ready(page)) return false;
		if (contains(page)) return true;
		if (m_count >= kQueueCapacity) return false;
		if (!m_cache->request(page)) return false;
		m_queue[(m_head + m_count) % kQueueCapacity] = page;
		++m_count;
		return true;
	}

	/// Copia hasta `max_words` palabras de la página activa o de la siguiente.
	/// \return `true` si alguna página quedó completa en esta llamada.
	[[nodiscard]] bool step(u16 max_words) noexcept {
		if (!m_cache.valid() || m_page_bytes == 0u || max_words == 0u) return false;
		if (!m_active) {
			if (m_count == 0u) return false;
			m_active_page = m_queue[m_head];
			m_head = static_cast<u16>((m_head + 1u) % kQueueCapacity);
			--m_count;
			m_active = true;
			m_progress = 0u;
		}
		const u32 page_base = u32(m_active_page) * m_page_bytes;
		const u32 source_base = u32(m_active_page) * m_source_stride;
		if (page_base + m_page_bytes > m_destination.size() ||
		    source_base + m_page_bytes > m_source.size()) {
			fail_active();
			return false;
		}
		const u32 words = m_page_bytes / 2u;
		const u32 source_word_base = source_base / 2u;
		const u32 destination_word_base = page_base / 2u;
		const u16* source = reinterpret_cast<const u16*>(m_source.data());
		u16* destination = reinterpret_cast<u16*>(m_destination.address().ptr());
		u32 remaining = words - m_progress;
		const u32 todo = remaining < max_words ? remaining : max_words;
		for (u32 i = 0u; i < todo; ++i) {
			destination[destination_word_base + m_progress + i] =
				source[source_word_base + m_progress + i];
		}
		m_progress += todo;
		if (m_progress < words) return false;
		m_cache->complete(m_active_page);
		m_active = false;
		return true;
	}

	[[nodiscard]] bool active() const noexcept { return m_active; }
	/// Páginas encoladas o en copia activa.
	[[nodiscard]] u16 pending() const noexcept {
		return static_cast<u16>(m_count + (m_active ? 1u : 0u));
	}
	[[nodiscard]] u16 progress_words() const noexcept { return m_progress; }

private:
	/// `true` si la página ya está en cola o activa.
	[[nodiscard]] bool contains(u16 page) const noexcept {
		if (m_active && m_active_page == page) return true;
		for (u16 i = 0u; i < m_count; ++i) {
			if (m_queue[(m_head + i) % kQueueCapacity] == page) return true;
		}
		return false;
	}
	/// Descarta la página activa y la devuelve al estado Missing.
	void fail_active() noexcept {
		if (m_cache.valid()) (void)m_cache->evict(m_active_page);
		m_active = false;
		m_progress = 0u;
	}

	eng::Ref<TilePageCache> m_cache {};
	eng::ChipView<eng::PatternTag> m_destination {};
	eng::Span<const u8> m_source {};
	u16 m_page_bytes = 0u;
	u32 m_source_stride = 0u;
	eng::util::Array<u16, kQueueCapacity> m_queue {};
	u16 m_head = 0u;
	u16 m_count = 0u;
	bool m_active = false;
	u16 m_active_page = 0u;
	u16 m_progress = 0u;
};

} // namespace eng::map
