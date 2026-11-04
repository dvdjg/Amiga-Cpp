// HOST-517: índice espacial incremental de celdas animadas.

#include <eng/field/tile_visibility_index.hpp>

#include <cstdio>

namespace {

constexpr eng::u16 kMapTiles = 128u;
constexpr eng::u16 kCells = 2048u;
constexpr eng::u16 kVisibleTiles = 512u;

using Index = eng::playfield::TileVisibilityIndex<kCells, kVisibleTiles>;

eng::playfield::TileAnimationCellView g_cells[kCells] {};
Index g_index {};

bool check(bool condition, const char* what) {
	if (!condition) std::printf("FALLO: %s\n", what);
	return condition;
}

bool brute_visible(const Index::Config& cfg, eng::s32 camx, eng::s32 camy,
		   eng::u16 cell) {
	const eng::playfield::TileAnimationCellView& c = g_cells[cell];
	eng::s32 map_w = static_cast<eng::s32>(cfg.map_tiles_w) * cfg.tile_w;
	eng::s32 map_h = static_cast<eng::s32>(cfg.map_tiles_h) * cfg.tile_h;
	eng::s32 sx = static_cast<eng::s32>(c.x) * cfg.tile_w - camx;
	eng::s32 sy = static_cast<eng::s32>(c.y) * cfg.tile_h - camy;
	if (cfg.wrap_x && map_w > 0) {
		sx %= map_w;
		if (sx < 0) sx += map_w;
	}
	if (cfg.wrap_y && map_h > 0) {
		sy %= map_h;
		if (sy < 0) sy += map_h;
	}
	return sx + static_cast<eng::s32>(cfg.tile_w) > 0 &&
	       sx < static_cast<eng::s32>(cfg.viewport_w) &&
	       sy + static_cast<eng::s32>(cfg.tile_h) > 0 &&
	       sy < static_cast<eng::s32>(cfg.viewport_h);
}

bool compare_visible(const Index::Config& cfg, eng::s32 camx, eng::s32 camy) {
	for (eng::u16 i = 0u; i < kCells; ++i) {
		const bool a = g_index.is_visible(i);
		const bool b = brute_visible(cfg, camx, camy, i);
		if (a != b) {
			std::printf("mismatch cam=%d,%d cell=%u index=%d brute=%d\n",
				    static_cast<int>(camx), static_cast<int>(camy), i,
				    a ? 1 : 0, b ? 1 : 0);
			return false;
		}
	}
	return true;
}

} // namespace

int main() {
	Index::Config cfg {};
	cfg.map_tiles_w = kMapTiles;
	cfg.map_tiles_h = kMapTiles;
	cfg.tile_w = 16u;
	cfg.tile_h = 16u;
	cfg.viewport_w = 320u;
	cfg.viewport_h = 208u;
	cfg.ring_height = 288u;
	cfg.display_offset = 0u;
	cfg.cell_y_offset = 16u;
	for (eng::u16 i = 0u; i < kCells; ++i) {
		g_cells[i].x = static_cast<eng::u16>((i * 7u + 3u) % kMapTiles);
		g_cells[i].y = static_cast<eng::u16>((i * 29u + 11u) % kMapTiles);
		g_cells[i].layer = 0u;
	}
	if (!check(g_index.configure({g_cells, kCells}, cfg), "configure")) return 1;
	check(g_index.bucket_count() > 0u, "hay buckets");

	g_index.reset_camera(0, 0);
	check(compare_visible(cfg, 0, 0), "visibles en origen");
	check(g_index.visible_count() > 0u, "ventana inicial poblada");
	check(g_index.stats().bucket_queries <= kVisibleTiles, "consultas acotadas");

	const eng::u32 added_before = g_index.stats().cells_added;
	const eng::u32 removed_before = g_index.stats().cells_removed;
	check(g_index.update_camera(16, 0), "mover 1 tile X");
	check(compare_visible(cfg, 16, 0), "visibles tras mover 1 tile X");
	check(g_index.stats().cells_added - added_before < kCells / 4u,
	      "solo entra una franja X");
	check(g_index.stats().cells_removed - removed_before < kCells / 4u,
	      "solo sale una franja X");

	const eng::u32 added_at_tile = g_index.stats().cells_added;
	const eng::u32 removed_at_tile = g_index.stats().cells_removed;
	check(g_index.update_camera(17, 3), "mover dentro del mismo tile");
	check(g_index.stats().cells_added == added_at_tile &&
	      g_index.stats().cells_removed == removed_at_tile,
	      "movimiento sub-tile no cambia el conjunto");
	check(compare_visible(cfg, 17, 3), "visibles tras movimiento sub-tile");

	check(g_index.update_camera(100u * 16u, 80u * 16u), "mover lejos");
	check(compare_visible(cfg, 100u * 16u, 80u * 16u), "visibles lejos");
	check(g_index.stats().bucket_queries / g_index.stats().updates <= kVisibleTiles,
	      "consultas por actualización acotadas");

	Index wrap_index {};
	cfg.wrap_x = true;
	cfg.wrap_y = true;
	if (!check(wrap_index.configure({g_cells, kCells}, cfg), "configure wrap")) return 1;
	wrap_index.reset_camera(0, 0);
	check(wrap_index.update_camera(127u * 16u + 8u, 127u * 16u + 8u), "update wrap");
	eng::u32 wrap_visible = 0u;
	for (eng::u16 i = 0u; i < kCells; ++i) {
		if (brute_visible(cfg, 127u * 16u + 8u, 127u * 16u + 8u, i)) ++wrap_visible;
	}
	check(wrap_index.visible_count() == wrap_visible, "recuento wrap");

	if (g_index.visible_count() == 0u) return 1;
	std::printf("HOST-517 OK: índice incremental, buckets y wrap.\n");
	return 0;
}
