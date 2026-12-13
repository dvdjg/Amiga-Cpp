// ============================================================================
// Test HOST-521: conversor planar -> X-Limited equivale al builder por filas.
// ============================================================================
//
// El asset de tilemap guarda `[tile][row][plane]`; el motor DPF consume un
// BlocksBitmap interleaved de 40 B por planelinea. El test construye ambos
// caminos con la misma fuente y compara tamano y bytes.

#include <cstdio>

#include <eng/field/xlimited_scene.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

constexpr eng::u16 kTiles = 32u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kPlanes = 3u;
constexpr eng::u16 kStride = static_cast<eng::u16>(kTile * kPlanes);

eng::u16 source_row(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane) {
	return static_cast<eng::u16>((glyph * 257u) ^ (variant * 131u) ^
				      (row * 17u) ^ (plane * 4099u));
}

eng::u16 source_bank[kTiles * kStride] {};

} // namespace

int main() {
	std::printf("== HOST-521 xlimited planar conversion ==\n");
	for (eng::u16 tile = 0u; tile < kTiles; ++tile) {
		const eng::u8 glyph = static_cast<eng::u8>(tile & 15u);
		const eng::u8 variant = static_cast<eng::u8>((tile >> 4u) & 3u);
		for (eng::u8 row = 0u; row < kTile; ++row) {
			for (eng::u8 plane = 0u; plane < kPlanes; ++plane) {
				source_bank[tile * kStride + row * kPlanes + plane] =
					source_row(glyph, variant, row, plane);
			}
		}
	}

	alignas(16) eng::u8 chip[64u * 1024u] {};
	eng::MemoryManager memory {};
	check(memory.configure(chip, sizeof(chip), nullptr, 0u, nullptr, 0u, 16u),
	      "MemoryManager Chip");

	const auto by_rows = eng::playfield::xlimited_build_blocks_bitmap(
		memory, kPlanes, kTile, kTile, kTiles, &source_row);
	const auto by_planar = eng::playfield::xlimited_build_blocks_bitmap_from_planar(
		memory, kPlanes, kTile, kTile, kTiles, source_bank, kStride);
	check(by_rows.valid() && by_planar.valid(), "ambos bancos validos");
	check(by_rows.size() == by_planar.size(), "mismo tamano de banco");
	bool same = by_rows.size() == by_planar.size();
	for (eng::usize i = 0u; same && i < by_rows.size(); ++i) {
		same = by_rows.data()[i] == by_planar.data()[i];
	}
	check(same, "bytes identicos entre callbacks y planar");
	if (g_fail == 0) std::printf("OK: conversor planar equivalente bit a bit.\n");
	return g_fail == 0 ? 0 : 1;
}
