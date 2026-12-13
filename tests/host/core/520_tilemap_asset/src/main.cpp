// ============================================================================
// Test HOST-520: asset de tilemap en eng::Assets.
// ============================================================================
//
// Copia banco + mapa + paleta a Chip y entrega un TilemapView listo para
// TileScroll::set_tilemap, sin que el juego vea Block ni offsets.

#include <cstdio>

#include <eng/api/assets.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}
alignas(16) eng::u8 g_chip[16u * 1024u];
const eng::u16 g_bank[4] = {1u, 2u, 3u, 4u};
const eng::u16 g_tiles[4] = {2u, 3u, 0u, 1u};
const eng::u16 g_palette[4] = {0x000u, 0x123u, 0x456u, 0x789u};
} // namespace

int main() {
	std::printf("== HOST-520 tilemap asset ==\n");
	eng::MemoryManager memory {};
	check(memory.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u),
	      "MemoryManager Chip");
	eng::Assets assets {};
	assets.bind(memory);
	const eng::PaletteWords palette {g_palette, 4u};
	check(assets.add_tilemap("level", g_bank, 4u, 2u, g_tiles, 2u, 2u, palette),
	      "add_tilemap");
	const auto map = assets.tilemap("level");
	const auto typed = assets.load<eng::playfield::TilemapView>("level");
	check(typed.valid() && typed.tiles == map.tiles, "load<TilemapView>");
	check(map.valid(), "tilemap valido");
	check(map.bank != nullptr && map.bank[0] == 1u && map.bank[1] == 2u,
	      "banco copiado");
	check(map.bank_stride_words == 2u && map.cols == 2u && map.rows == 2u,
	      "geometria del tilemap");
	check(map.tile_at(1u, 1u) == 1u && map.tile_at(0u, 1u) == 0u,
	      "ids de tile del mapa");
	check(map.palette.size() == 4u && map.palette[1] == 0x123u,
	      "paleta copiada");
	check(!assets.add_tilemap("level", g_bank, 4u, 2u, g_tiles, 2u, 2u),
	      "nombre duplicado rechazado");
	if (g_fail == 0) std::printf("OK: asset de tilemap copiado y ligable.\n");
	return g_fail == 0 ? 0 : 1;
}
