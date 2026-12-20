#pragma once

/// \file tile_page_prefetcher.hpp
/// **Prefetch cooperativo RAM -> Chip** de paginas de tiles. La fuente es un
/// `Span` de bytes residente (Fast/Slow/Chip) o un `TilePageSource` cooperativo;
/// el destino es una vista Chip. No bloquea el frame: el juego reparte
/// `step(max_words)` entre varios frames/VBlanks.

#include <eng/core/types/domains.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/map/tile_pages.hpp>
#include <eng/map/tile_page_slots.hpp>

namespace eng::map {

/// Fuente cooperativa de bytes de pagina (RAM, disco, descompresor...).
/// `begin` arranca la lectura; `poll` devuelve bytes copiados y 0 = pendiente.
struct TilePageSource {
	void* user = nullptr;
	bool (*begin)(void* user, u16 page, u32 byte_offset) = nullptr;
	u16 (*poll)(void* user, u16 page, eng::Span<u8> destination) = nullptr;

	/// `true` si hay usuario y ambos callbacks.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return user != nullptr && begin != nullptr && poll != nullptr;
	}
};

class TilePagePrefetcher {
public:
	static constexpr u16 kQueueCapacity = 8u;

	/// Configura la cola y el banco destino.
	/// \param cache cache logica de paginas; debe sobrevivir al prefetcher.
	/// \param destination banco Chip del banco de tiles.
	/// \param page_bytes bytes por pagina (par).
	/// \param source paginas fuente en RAM.
	/// \param source_page_stride bytes entre paginas fuente; 0 = `page_bytes`.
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
		m_source_progress = 0u;
		m_page_source = {};
		m_slots = {};
		m_requests = 0u;
		m_completed = 0u;
	}

	/// Liga la tabla de slots físicos; sin ella se copia a `page * page_bytes`.
	/// \param slots tabla que debe sobrevivir al prefetcher.
	/// \param slots tabla que debe sobrevivir al prefetcher.
	void bind_slots(TilePageSlots& slots) noexcept { m_slots = slots; }
	/// Liga una fuente cooperativa (RAM, disco o descompresor).
	void bind_source(const TilePageSource& source) noexcept { m_page_source = source; }

	/// Encola una pagina no residente. No copia todavia.
	[[nodiscard]] bool request(u16 page) noexcept {
		if (!m_cache.valid() || page >= m_cache->page_count()) return false;
		if (m_cache->ready(page)) {
			// Ready sin slot = caché lógica obsoleta tras un desalojo: se marca Missing para recargar.
			if (!m_slots.valid() || m_slots->slot_of(page) != TilePageSlots::kNoSlot) return false;
			if (!m_cache->evict(page)) return false;
		}
		if (contains(page)) return true;
		if (m_count >= kQueueCapacity) return false;
		if (!m_cache->request(page)) return false;
		m_queue[(m_head + m_count) % kQueueCapacity] = page;
		++m_count;
		++m_requests;
		return true;
	}

	/// Copia hasta `max_words` palabras o consume un bloque de la fuente.
	/// \return `true` si alguna pagina quedo completa en esta llamada.
	[[nodiscard]] bool step(u16 max_words) noexcept {
		if (!m_cache.valid() || m_page_bytes == 0u || max_words == 0u) return false;
		if (!m_active) {
			if (m_count == 0u) return false;
			m_active_page = m_queue[m_head];
			m_head = static_cast<u16>((m_head + 1u) % kQueueCapacity);
			--m_count;
			m_active = true;
			if (m_slots.valid()) {
				m_active_slot = m_slots->assign(*m_cache, m_active_page);
				if (m_active_slot == TilePageSlots::kNoSlot) {
					fail_active();
					return false;
				}
			} else {
				m_active_slot = m_active_page;
			}
			m_progress = 0u;
			m_source_progress = 0u;
			if (m_page_source.valid() &&
			    !m_page_source.begin(m_page_source.user, m_active_page, 0u)) {
				fail_active();
				return false;
			}
		}
		const u32 page_base = u32(m_active_slot) * m_page_bytes;
		if (page_base + m_page_bytes > m_destination.size()) {
			fail_active();
			return false;
		}
		u8* destination = m_destination.address().ptr() + page_base;
		if (m_page_source.valid()) {
			const u32 remaining = m_page_bytes - m_source_progress;
			const u16 copied = m_page_source.poll(m_page_source.user, m_active_page,
				eng::Span<u8> {destination + m_source_progress, remaining});
			if (copied == 0u) return false;
			m_source_progress += copied > remaining ? remaining : copied;
			if (m_source_progress < m_page_bytes) return false;
		} else {
			const u32 source_base = u32(m_active_page) * m_source_stride;
			if (source_base + m_page_bytes > m_source.size()) {
				fail_active();
				return false;
			}
			const u32 words = m_page_bytes / 2u;
			const u32 source_word_base = source_base / 2u;
			const u16* source = reinterpret_cast<const u16*>(m_source.data());
			u16* destination_words = reinterpret_cast<u16*>(destination);
			u32 remaining = words - m_progress;
			const u32 todo = remaining < max_words ? remaining : max_words;
			for (u32 i = 0u; i < todo; ++i) {
				destination_words[m_progress + i] = source[source_word_base + m_progress + i];
			}
			m_progress += todo;
			if (m_progress < words) return false;
		}
		if (m_slots.valid()) m_slots->touch(m_active_page);
		m_cache->complete(m_active_page);
		++m_completed;
		m_active = false;
		return true;
	}

	[[nodiscard]] bool active() const noexcept { return m_active; }
	/// Paginas encoladas o en copia activa.
	[[nodiscard]] u16 pending() const noexcept {
		return static_cast<u16>(m_count + (m_active ? 1u : 0u));
	}
	[[nodiscard]] u16 progress_words() const noexcept { return m_progress; }
	/// Peticiones aceptadas desde `configure` (páginas que había que cargar).
	[[nodiscard]] eng::u32 requested_pages() const noexcept { return m_requests; }
	/// Páginas completadas desde `configure` (bytes transferidos = `completed_pages() * page_bytes`).
	[[nodiscard]] eng::u32 completed_pages() const noexcept { return m_completed; }
	/// Bytes copiados a Chip por páginas completadas desde `configure`.
	[[nodiscard]] eng::u32 bytes_completed() const noexcept {
		return completed_pages() * static_cast<eng::u32>(m_page_bytes);
	}

private:
	/// `true` si la pagina ya esta en cola o activa.
	[[nodiscard]] bool contains(u16 page) const noexcept {
		if (m_active && m_active_page == page) return true;
		for (u16 i = 0u; i < m_count; ++i) {
			if (m_queue[(m_head + i) % kQueueCapacity] == page) return true;
		}
		return false;
	}
	/// Descarta la pagina activa y la devuelve al estado Missing.
	void fail_active() noexcept {
		if (m_slots.valid()) m_slots->release(m_active_page);
		if (m_cache.valid()) (void)m_cache->evict(m_active_page);
		m_active = false;
		m_progress = 0u;
	}

	eng::Ref<TilePageCache> m_cache {};
	TilePageSource m_page_source {};
	eng::Ref<TilePageSlots> m_slots {};
	eng::ChipView<eng::PatternTag> m_destination {};
	eng::Span<const u8> m_source {};
	u16 m_page_bytes = 0u;
	u32 m_source_stride = 0u;
	eng::util::Array<u16, kQueueCapacity> m_queue {};
	u16 m_head = 0u;
	u16 m_count = 0u;
	bool m_active = false;
	u16 m_active_page = 0u;
	u16 m_active_slot = 0u;
	u16 m_progress = 0u;
	u32 m_source_progress = 0u;
	eng::u32 m_requests = 0u;  ///< peticiones aceptadas desde `configure`.
	eng::u32 m_completed = 0u; ///< páginas completadas desde `configure`.
};

} // namespace eng::map
