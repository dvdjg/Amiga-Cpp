// HOST-515: prefetch cooperativo de páginas RAM -> Chip.

#include <eng/map/tile_page_prefetcher.hpp>

#include <cstdio>

namespace {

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
	ok &= check(cache.ready(0u) && cache.ready(1u), "páginas 0/1 listas");

	if (!ok) {
		std::printf("HOST-515 FALLO\n");
		return 1;
	}
	std::printf("HOST-515 OK: prefetch RAM -> Chip por slices.\n");
	return 0;
}
