// Genera los blobs del manifiesto de 500 Caverna desde el arte procedural.
// Uso (desde la raíz del repo):
//   g++ -std=gnu++23 -I engine/include tools/assets/gen-caverna-assets.cpp \
//       games/500_caverna/src/caverna_art.cpp -o out/gen-caverna-assets
//   ./out/gen-caverna-assets
#include <cstdio>
#include <fstream>

#include "../../games/500_caverna/src/caverna_art.hpp"

namespace {
void write_words(const char* path, const eng::u16* words, eng::u32 count) {
	std::ofstream out(path, std::ios::binary);
	for (eng::u32 i = 0u; i < count; ++i) {
		out.put(static_cast<char>((words[i] >> 8u) & 0xffu));
		out.put(static_cast<char>(words[i] & 0xffu));
	}
}

void write_bank(const char* path, eng::u16 (*row)(eng::u8, eng::u8, eng::u8, eng::u8)) {
	std::ofstream out(path, std::ios::binary);
	for (eng::u16 tile = 0u; tile < caverna_art::kTilesetCount; ++tile) {
		const eng::u8 glyph = static_cast<eng::u8>(tile & 15u);
		const eng::u8 variant = static_cast<eng::u8>((tile >> 4u) & 3u);
		for (eng::u8 y = 0u; y < caverna_art::kTile; ++y) {
			for (eng::u8 plane = 0u; plane < caverna_art::kPlanes; ++plane) {
				const eng::u16 word = row(glyph, variant, y, plane);
				out.put(static_cast<char>((word >> 8u) & 0xffu));
				out.put(static_cast<char>(word & 0xffu));
			}
		}
	}
}
} // namespace

int main() {
	caverna_art::build();
	write_bank("games/500_caverna/assets/cave_bank.dat", &caverna_art::cave_row);
	write_bank("games/500_caverna/assets/terrain_bank.dat", &caverna_art::terrain_row);
	write_words("games/500_caverna/assets/cave_tiles.dat",
		    caverna_art::background_cells().data(),
		    static_cast<eng::u32>(caverna_art::background_cells().size()));
	write_words("games/500_caverna/assets/terrain_tiles.dat",
		    caverna_art::map_cells().data(),
		    static_cast<eng::u32>(caverna_art::map_cells().size()));
	write_words("games/500_caverna/assets/caverna_palette.dat",
		    caverna_art::palette().data(),
		    static_cast<eng::u32>(caverna_art::palette().size()));
	return 0;
}
