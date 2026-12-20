// HOST-515: prefetch cooperativo de páginas RAM -> Chip.

#include <eng/map/tile_page_prefetcher.hpp>

#include <cstdio>

namespace {

bool begin_source(void*, eng::u16, eng::u32) { return true; }
bool begin_fail(void*, eng::u16, eng::u32) { return false; }
eng::u16 poll_source(void*, eng::u16, eng::Span<eng::u8> destination) {
	for (eng::usize i = 0u; i < destination.size(); ++i) destination[i] = 0xa5u;
	return static_cast<eng::u16>(destination.size());
}

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

} // namespace

int main() {
	eng::u8 source[64] {};
	eng::u8 destination[64] {};
	for (eng::u16 i = 0u; i < sizeof(source); ++i) source[i] = static_cast<eng::u8>(i + 1u);
	const eng::ChipView<eng::PatternTag> chip =
		eng::as_chip(eng::Pattern {destination, sizeof(destination)});
	eng::map::TilePageCache cache;
	cache.configure(4u, 1u);
	cache.evict(0u); cache.evict(1u); cache.evict(2u);
	eng::map::TilePagePrefetcher prefetcher;
	prefetcher.configure(cache, chip, 16u, {source, sizeof(source)}, 16u);

	bool ok = check(cache.page_count() == 4u, "page count");
	ok &= check(prefetcher.request(2u), "encola página 2");
	ok &= check(prefetcher.pending() == 1u, "una pendiente");
	ok &= check(!cache.ready(2u) && cache.state(2u) == eng::map::TilePageState::Pending,
		    "página pendiente");
	ok &= check(!prefetcher.step(4u), "primer slice no completa");
	ok &= check(prefetcher.progress_words() == 4u, "progreso de palabras");
	ok &= check(prefetcher.step(4u), "segundo slice completa");
	ok &= check(cache.ready(2u), "página lista");
	ok &= check(destination[32u] == 33u && destination[47u] == 48u, "datos copiados");
	ok &= check(!prefetcher.request(9u), "rechaza página fuera de rango");

	ok &= check(prefetcher.request(0u) && prefetcher.request(1u), "cola de dos páginas");
	ok &= check(prefetcher.step(16u) && prefetcher.step(16u), "vacía la cola");
	cache.evict(3u);
	eng::map::TilePageSource bound {};
	bound.begin = begin_source;
	bound.poll = poll_source;
	bound.user = &cache;
	prefetcher.bind_source(bound);
	ok &= check(prefetcher.request(3u) && prefetcher.step(1u), "fuente cooperativa completa");
	ok &= check(cache.ready(3u) && destination[48u] == 0xa5u, "bytes de fuente");
	eng::map::TilePageCache slot_cache;
	slot_cache.configure(4u, 1u);
	slot_cache.evict(2u);
	eng::map::TilePageSlots slots;
	slots.configure(4u, 2u);
	eng::map::TilePagePrefetcher slot_prefetcher;
	slot_prefetcher.configure(slot_cache, chip, 16u, {source, sizeof(source)}, 16u);
	slot_prefetcher.bind_slots(slots);
	ok &= check(slot_prefetcher.request(2u) && slot_prefetcher.step(16u), "prefetch a slot");
	ok &= check(slots.slot_of(2u) == 0u && slot_cache.ready(2u), "slot asignado");
	ok &= check(destination[0] == 33u, "datos de página en slot");
	ok &= check(slot_prefetcher.requested_pages() == 1u && slot_prefetcher.completed_pages() == 1u &&
	      slot_prefetcher.bytes_completed() == 16u && slots.evictions() == 0u, "métricas iniciales");
	// Una página Ready sin slot (caché lógica obsoleta) se recarga en vez de quedarse placeholder.
	ok &= check(slot_prefetcher.request(0u) && slot_prefetcher.step(16u), "página ready sin slot se recarga");
	ok &= check(slots.slot_of(0u) == 1u && slot_cache.ready(0u) && destination[16] == 1u, "página 0 en slot libre");
	ok &= check(slot_prefetcher.request(1u) && slot_prefetcher.step(16u), "tercera página fuerza desalojo LRU");
	ok &= check(slots.slot_of(1u) == 0u && slots.slot_of(2u) == eng::map::TilePageSlots::kNoSlot &&
	      !slot_cache.ready(2u) && slots.evictions() == 1u && slots.last_evicted() == 2u,
	      "desalojo LRU consistente");
	ok &= check(slot_prefetcher.request(2u) && slot_prefetcher.step(16u), "víctima desalojada se recarga");
	ok &= check(slots.slot_of(2u) == 1u && slots.slot_of(0u) == eng::map::TilePageSlots::kNoSlot &&
	      !slot_cache.ready(0u) && slots.evictions() == 2u && slots.last_evicted() == 0u,
	      "segundo desalojo LRU");
	ok &= check(slot_prefetcher.requested_pages() == 4u && slot_prefetcher.completed_pages() == 4u &&
	      slot_prefetcher.bytes_completed() == 64u, "métricas de recargas");
	eng::map::TilePageCache fail_cache;
	fail_cache.configure(4u, 1u);
	fail_cache.evict(2u);
	eng::map::TilePageSlots fail_slots;
	fail_slots.configure(4u, 2u);
	eng::map::TilePagePrefetcher fail_prefetcher;
	fail_prefetcher.configure(fail_cache, chip, 16u, {source, sizeof(source)}, 16u);
	fail_prefetcher.bind_slots(fail_slots);
	eng::map::TilePageSource fail_source {};
	fail_source.begin = begin_fail;
	fail_source.poll = poll_source;
	fail_source.user = &fail_cache;
	fail_prefetcher.bind_source(fail_source);
	ok &= check(fail_prefetcher.request(2u) && !fail_prefetcher.step(4u), "fallo de fuente no completa");
	ok &= check(fail_slots.slot_of(2u) == eng::map::TilePageSlots::kNoSlot && !fail_cache.ready(2u), "fallo libera slot");

	if (!ok) {
		std::printf("HOST-515 FALLO\n");
		return 1;
	}
	std::printf("HOST-515 OK: prefetch RAM -> Chip por slices.\n");
	return 0;
}
