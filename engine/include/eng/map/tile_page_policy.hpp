#pragma once

/// \file tile_page_policy.hpp
/// **Política de prefetch por chunks**: alinea las páginas visibles a bloques y
/// pide también los bloques de lookahead. No conoce el origen (RAM, disco o
/// descompresor); solo alimenta `TilePagePrefetcher`.

#include <eng/core/types/types.hpp>
#include <eng/map/tile_page_prefetcher.hpp>

namespace eng::map {

class TilePageChunkPolicy {
public:
	/// \param page_count páginas totales del banco.
	/// \param pages_per_chunk páginas por chunk (>0).
	/// \param lookahead_chunks chunks extra a cada lado.
	void configure(u16 page_count, u16 pages_per_chunk = 8u,
		       u16 lookahead_chunks = 1u) noexcept {
		m_page_count = page_count;
		m_pages_per_chunk = pages_per_chunk == 0u ? 1u : pages_per_chunk;
		m_lookahead = lookahead_chunks;
	}

	/// Encola las páginas de los chunks que cubren `[first,last]` más lookahead.
	/// \return número de páginas aceptadas por el prefetcher.
	[[nodiscard]] u16 request_window(TilePagePrefetcher& prefetcher,
					 u16 first_page, u16 last_page) noexcept {
		if (m_page_count == 0u || first_page >= m_page_count) return 0u;
		if (last_page >= m_page_count) last_page = static_cast<u16>(m_page_count - 1u);
		if (last_page < first_page) last_page = first_page;
		const u16 first_chunk = static_cast<u16>(first_page / m_pages_per_chunk);
		const u16 last_chunk = static_cast<u16>(last_page / m_pages_per_chunk);
		u16 accepted = 0u;
		for (u16 chunk = first_chunk; chunk <= last_chunk; ++chunk) {
			accepted = static_cast<u16>(accepted + request_chunk(prefetcher, chunk));
			if (accepted >= TilePagePrefetcher::kQueueCapacity) break;
		}
		for (u16 i = 1u; i <= m_lookahead; ++i) {
			const u16 lookahead = request_chunk(prefetcher, static_cast<u16>(last_chunk + i));
			if (lookahead != 0u) accepted = static_cast<u16>(accepted + lookahead);
			if (accepted >= TilePagePrefetcher::kQueueCapacity) break;
		}
		return accepted;
	}

	/// Encola un chunk completo.
	[[nodiscard]] u16 request_chunk(TilePagePrefetcher& prefetcher,
					u16 chunk) noexcept {
		if (chunk >= chunk_count()) return 0u;
		const u16 first = static_cast<u16>(chunk * m_pages_per_chunk);
		const u16 end = static_cast<u16>(first + m_pages_per_chunk);
		u16 accepted = 0u;
		for (u16 page = first; page < end && page < m_page_count; ++page) {
			if (prefetcher.request(page)) ++accepted;
			if (accepted >= TilePagePrefetcher::kQueueCapacity) break;
		}
		return accepted;
	}

	/// Numero de chunks que cubren el banco completo.
	[[nodiscard]] constexpr u16 chunk_count() const noexcept {
		return m_page_count == 0u ? 0u :
			static_cast<u16>((m_page_count + m_pages_per_chunk - 1u) / m_pages_per_chunk);
	}
	[[nodiscard]] constexpr u16 pages_per_chunk() const noexcept { return m_pages_per_chunk; }

private:
	u16 m_page_count = 0u;
	u16 m_pages_per_chunk = 8u;
	u16 m_lookahead = 1u;
};

} // namespace eng::map
