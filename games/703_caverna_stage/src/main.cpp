// 703 CAVERNA STAGE - corte de migracion D de 500_caverna sobre la ruta de escenario DPF.
//
// Unico include del engine: <eng/api/game_api.hpp>. Declara un `eng::StageTilemap` DPF 3+3
// con los tilemaps/paleta de 500 y actores sprite HW D (jugador + ocho enemigos); el host
// `run_stage_game` materializa TilemapWorld/Xlimited y conduce el scroll hardware.

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::s16 kViewW = 320;
constexpr eng::s16 kViewH = 208;
constexpr eng::u8 kEnemyCount = 8u;
constexpr eng::s16 kEnemyWorldX[kEnemyCount] {40, 88, 184, 232, 280, 336, 392, 440};
constexpr eng::s16 kEnemyWorldY[kEnemyCount] {96, 72, 112, 80, 64, 120, 88, 104};
constexpr eng::s16 kPlayerW = 16;
constexpr eng::s16 kPlayerH = 16;
constexpr eng::s16 kGravity = 1;
constexpr eng::s16 kJump = -8;

struct CavernaStageGame {
	eng::StageTilemap map {};
	eng::Bitmap player_bmp {};
	eng::Bitmap enemy_bmp[3] {};
	eng::s32 scroll_x = 0;
	eng::s16 px = 200;
	eng::s16 py = 112;
	eng::s16 vy = 0;
	bool grounded = false;
	bool auto_mode = true;
	eng::u32 tick = 0u;
	bool jump_prev = false;

	static bool solid(const eng::Tilemap& tm, eng::s16 wx, eng::s16 wy) noexcept {
		if (wx < 0 || wy < 0) return true;
		const eng::u16 col = static_cast<eng::u16>(wx >> 4);
		const eng::u16 row = static_cast<eng::u16>(wy >> 4);
		if (col >= tm.cols() || row >= tm.rows()) return true;
		const eng::u16 t = tm.tile_at(col, row);
		return t >= 2u && t <= 13u;
	}
	static bool box_solid(const eng::Tilemap& tm, eng::s16 x, eng::s16 y) noexcept {
		return solid(tm, x, y) || solid(tm, static_cast<eng::s16>(x + kPlayerW - 1), y) ||
		       solid(tm, x, static_cast<eng::s16>(y + kPlayerH - 1)) ||
		       solid(tm, static_cast<eng::s16>(x + kPlayerW - 1),
			     static_cast<eng::s16>(y + kPlayerH - 1));
	}
	void update_actor_positions(auto& app) {
		(void)app.move_sprite(0u, static_cast<eng::s16>(px - scroll_x),
				      static_cast<eng::s16>(py));
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			const eng::s16 ex = static_cast<eng::s16>(kEnemyWorldX[i] - scroll_x);
			const eng::s16 ey = static_cast<eng::s16>(kEnemyWorldY[i]);
			(void)app.move_sprite(static_cast<eng::u8>(i + 1u), ex, ey);
		}
	}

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
		player_bmp = app.assets().bitmap("player");
		enemy_bmp[0] = app.assets().bitmap("enemy1");
		enemy_bmp[1] = app.assets().bitmap("enemy2");
		enemy_bmp[2] = app.assets().bitmap("enemy3");
		(void)app.add_sprite(0u, player_bmp, static_cast<eng::s16>(px - scroll_x), py);
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			(void)app.add_sprite(static_cast<eng::u8>(i + 1u), enemy_bmp[i % 3u],
					     static_cast<eng::s16>(kEnemyWorldX[i] - scroll_x),
					     kEnemyWorldY[i]);
		}
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		++tick;
		eng::s16 dx = 0;
		if (in.key_held(eng::Key::Left) || in.pad0.left || in.pad1.left) { dx = -2; auto_mode = false; }
		if (in.key_held(eng::Key::Right) || in.pad0.right || in.pad1.right) { dx = 2; auto_mode = false; }
		const bool jump_down = in.key_pressed(eng::Key::Space) || in.pad0_pressed().fire ||
				       in.pad1_pressed().fire || in.key_pressed(eng::Key::Up) ||
				       in.pad0_pressed().up || in.pad1_pressed().up;
		if (jump_down) auto_mode = false;
		if (auto_mode) dx = 2;
		if (jump_down && !jump_prev && grounded) {
			vy = kJump;
			grounded = false;
		}
		jump_prev = jump_down;

		// Auto-demo: salta los monticulos que bloquean el avance.
		if (auto_mode && grounded && dx > 0 && box_solid(map.foreground, static_cast<eng::s16>(px + dx), py)) {
			vy = kJump;
			grounded = false;
		}
		// Movimiento horizontal con colision por celdas del tilemap D.
		if (dx != 0) {
			const eng::s16 nx = static_cast<eng::s16>(px + dx);
			if (!box_solid(map.foreground, nx, py)) px = nx;
		}
		// Gravedad y colision vertical.
		vy = static_cast<eng::s16>(vy + kGravity);
		const eng::s16 ny = static_cast<eng::s16>(py + vy);
		if (!box_solid(map.foreground, px, ny)) {
			py = ny;
			grounded = false;
		} else {
			if (vy > 0) {
				const eng::s16 bottom_row = static_cast<eng::s16>((py + vy + kPlayerH - 1) >> 4);
				py = static_cast<eng::s16>(bottom_row * 16 - kPlayerH);
				grounded = true;
			} else if (vy < 0) {
				const eng::s16 top_row = static_cast<eng::s16>((py + vy) >> 4);
				py = static_cast<eng::s16>(top_row * 16 + 16);
			}
			vy = 0;
		}
		const eng::s32 max_x =
			static_cast<eng::s32>(map.background.cols()) * 16 - static_cast<eng::s32>(kViewW);
		eng::s32 target = static_cast<eng::s32>(px) - 152;
		if (target < 0) target = 0;
		if (target > max_x) target = max_x;
		scroll_x = target;
		map.scroll_x = scroll_x;
		map.scroll_y = 0;
		update_actor_positions(app);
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
	display.version_minor = 2u;
	CavernaStageGame game {};
	return eng::run_stage_game(game, display);
}
