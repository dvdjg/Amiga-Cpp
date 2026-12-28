// 703 CAVERNA STAGE - corte de migracion D de 500_caverna sobre la ruta de escenario DPF.
//
// Unico include del engine: <eng/api/game_api.hpp>. Declara un `eng::StageTilemap` DPF 3+3
// con los tilemaps/paleta de 500 (`app.assets().tileset("cave"/"terrain")`), y el host
// `run_stage_game` lo materializa en `TilemapWorld`/Xlimited con scroll hardware por Copper.
// No incluye cabeceras internas, manifiesto generado, `INCBIN` ni nombras motores/planos.

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::s16 kViewW = 320;
constexpr eng::s16 kViewH = 208;

struct CavernaStageGame {
	eng::StageTilemap map {};
	eng::s32 scroll_x = 64;
	eng::s16 dir = 1;
	eng::s16 speed = 2;

	void init(auto& app) {
		map.background = app.assets().tileset("cave");
		map.foreground = app.assets().tileset("terrain");
		map.palette = app.assets().palette("pal");
		map.view_w = static_cast<eng::u16>(kViewW);
		map.view_h = static_cast<eng::u16>(kViewH);
		map.tile_w = 16u;
		map.tile_h = 16u;
		map.planes = 3u;
		map.ring_height = 240u;
		map.tileset_count = 128u;
		map.background_empty_tile = 15u;
		map.foreground_empty_tile = 0u;
		map.scroll_x = scroll_x;
		map.scroll_y = 0;
		if (map.valid()) {
			(void)app.set_tilemap(map);
		}
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		if (in.key_held(eng::Key::Left) || in.pad0.left || in.pad1.left) dir = -1;
		else if (in.key_held(eng::Key::Right) || in.pad0.right || in.pad1.right) dir = 1;
		if (in.key_held(eng::Key::Up) || in.pad0.up || in.pad1.up) speed = 4;
		else if (in.key_held(eng::Key::Down) || in.pad0.down || in.pad1.down) speed = 2;
		const eng::s32 max_x =
			static_cast<eng::s32>(map.background.cols()) * 16 - static_cast<eng::s32>(kViewW);
		scroll_x += static_cast<eng::s32>(dir) * static_cast<eng::s32>(speed);
		if (scroll_x >= max_x) {
			scroll_x = max_x;
			dir = -1;
		} else if (scroll_x <= 0) {
			scroll_x = 0;
			dir = 1;
		}
		map.scroll_x = scroll_x;
		map.scroll_y = 0;
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = static_cast<eng::u16>(kViewW);
	display.height = static_cast<eng::u16>(kViewH);
	display.color_depth = 1u;
	display.name = "CAVERNA STAGE";
	display.number = 703u;
	display.version_major = 1u;
	display.version_minor = 1u;
	CavernaStageGame game {};
	return eng::run_stage_game(game, display);
}
