// HOST-516: política de chunks/lookahead sobre TilePagePrefetcher.

#include <eng/map/file_tile_page_source.hpp>
#include <eng/map/tile_page_policy.hpp>

#include <cstdio>
#include <type_traits>
#include <utility>

namespace {

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

using FileSource = eng::map::FileTilePageSource;
static_assert(std::is_same_v<decltype(std::declval<FileSource&>().source()),
			     eng::map::TilePageSource>,
	      "FileTilePageSource debe exponer TilePageSource");

} // namespace

int main() {
	eng::u8 source[32u * 16u] {};
	eng::u8 destination[32u * 16u] {};
	for (eng::u16 i = 0u; i < sizeof(source); ++i) source[i] = static_cast<eng::u8>(i);
	const eng::ChipView<eng::PatternTag> chip =
		eng::as_chip(eng::Pattern {destination, sizeof(destination)});
	eng::map::TilePageCache cache;
	cache.configure(32u, 1u);
	for (eng::u16 p = 0u; p < 32u; ++p) cache.evict(p);
	eng::map::TilePagePrefetcher prefetcher;
	prefetcher.configure(cache, chip, 16u, {source, sizeof(source)}, 16u);
	eng::map::TilePageChunkPolicy policy;
	policy.configure(32u, 4u, 1u);

	const eng::u16 accepted = policy.request_window(prefetcher, 9u, 9u);
	bool ok = check(accepted == 8u, "chunk visible + lookahead");
	ok &= check(prefetcher.pending() == 8u, "cola llena");
	for (eng::u16 i = 0u; i < 8u; ++i) (void)prefetcher.step(8u);
	ok &= check(cache.ready(8u) && cache.ready(9u) && cache.ready(15u),
		    "páginas del chunk listas");
	ok &= check(policy.chunk_count() == 8u, "chunk_count");
	ok &= check(policy.request_chunk(prefetcher, 100u) == 0u, "chunk fuera de rango");

	if (!ok) {
		std::printf("HOST-516 FALLO\n");
		return 1;
	}
	std::printf("HOST-516 OK: política de chunks y lookahead.\n");
	return 0;
}
