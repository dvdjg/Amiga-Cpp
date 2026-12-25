// 700 Arkanoid — juego de referencia de la API de juego 2D v1 (nivel D).
// Único include del engine: <eng/api/game_api.hpp>. Título -> juego (3 niveles) -> game over ->
// título, con paddle (ratón/pad), bola con ángulo por punto de impacto, ladrillos destructibles
// (mapa de tiles + sprites cookie-cut), power-up de paddle ancho, HUD, música + SFX por nombre y
// modo demo (auto-juego tras unos segundos sin input para automatizar los gates).
// Todo el texto se pinta con sprites pre-renderizados (1 blit por pieza; el rasterizado CPU de
// texto cuesta ~60k ciclos/3 palabras y rompería el presupuesto de 50 Hz).

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u8 kPlanes = 5u;

// Campo de juego: muros laterales 0..11 y 308..319; área útil x [12,308), y [24,256).
constexpr eng::s16 kLeftWall = 12;
constexpr eng::s16 kRightWall = 308;
constexpr eng::s16 kTopWall = 24;
constexpr eng::s16 kLostY = 248;

// Rejilla de ladrillos 18x10 de celdas 16x16 en (16,40).
constexpr eng::s16 kFieldX = 16;
constexpr eng::s16 kFieldY = 40;
constexpr eng::s16 kCell = 16;
constexpr eng::u8 kCols = 18u;
constexpr eng::u8 kRows = 10u;

constexpr eng::s16 kPaddleY = 224;
constexpr eng::s16 kPaddleH = 8;
constexpr eng::s16 kPaddleW = 32;
constexpr eng::s16 kPaddleWideW = 48;
constexpr eng::u32 kPowerFrames = 600u;
constexpr eng::s16 kBallHalf = 4; // caja lógica de la bola (8x8), en px
constexpr eng::s16 kBallDraw = 8; // sprite 16x16 con la bola centrada

// Paleta de 32 colores OCS (0x0RGB), idéntica a la del generador de assets.
constexpr eng::u16 kPalette[32] = {
	0x012, 0x013, 0x024, 0x035, 0x126, 0x327, 0x567, 0xacf,
	0x421, 0x953, 0xfb6, 0xb21, 0xf64, 0x710, 0xd82, 0xfc5,
	0x940, 0x2a2, 0x6e4, 0x161, 0x068, 0x4cf, 0x034, 0x60d,
	0xb4f, 0x406, 0xa84, 0xfda, 0x730, 0xdc3, 0xf4b, 0xdef,
};

// Velocidad angular de salida al golpear el paddle: 13 entradas para -60..+60 grados en pasos de
// 10 grados, en Q8 (sen/cos * 256). Con |índice| >= 2 se garantiza |vx| >= 0.34·v y |vy| >= 0.5·v.
constexpr eng::s32 kSinQ8[13] = {-222, -196, -165, -128, -88, -44, 0, 44, 88, 128, 165, 196, 222};
constexpr eng::s32 kCosQ8[13] = {128, 165, 196, 222, 241, 252, 256, 252, 241, 222, 196, 165, 128};

// Frames de la hoja `texts` (ver gen-assets.mjs): título, press-fire on/off, game over, victoria.
constexpr eng::u8 kTxtTitle1 = 0u;
constexpr eng::u8 kTxtTitle2 = 1u;
constexpr eng::u8 kTxtStartOn = 2u;
constexpr eng::u8 kTxtStartOff = 3u;
constexpr eng::u8 kTxtGameOver = 4u;
constexpr eng::u8 kTxtBallLost = 5u;
constexpr eng::u8 kTxtReturnOn = 6u;
constexpr eng::u8 kTxtReturnOff = 7u;
constexpr eng::u8 kTxtYouWin = 8u;
constexpr eng::u8 kTxtAllClear = 9u;
constexpr eng::u8 kTxtScoreLabel = 10u;

struct GameState {
	eng::u32 score = 0u;
	eng::u8 lives = 3u;
	eng::u8 level = 0u;
};

// Un dígito (sprite `digits`, frame 0..9) en (x, y); avance 8 px por dígito.
void draw_digit(eng::Screen& s, const eng::Sprite& digits, eng::s16 x, eng::s16 y, eng::u8 d) {
	if (digits.valid()) {
		(void)s.sprite(digits, x, y, d <= 9u ? d : 9u);
	}
}

void draw_number6(eng::Screen& s, const eng::Sprite& digits, eng::s16 x, eng::s16 y,
		  eng::u32 value) {
	eng::u32 v = value > 999999u ? 999999u : value;
	eng::u8 d[6] {};
	for (eng::u8 i = 0u; i < 6u; ++i) {
		d[5u - i] = static_cast<eng::u8>(v % 10u);
		v /= 10u;
	}
	for (eng::u8 i = 0u; i < 6u; ++i) {
		draw_digit(s, digits, static_cast<eng::s16>(x + static_cast<eng::s16>(i) * 8), y, d[i]);
	}
}

struct TitleScene;
struct OverScene;

/// Escena de fin: game over o victoria; vuelve al título tras unos frames o con fuego.
struct OverScene : eng::Scene {
	TitleScene* title = nullptr;
	GameState* state = nullptr;
	bool victory = false;
	eng::u8 phase = 0u;
	eng::u8 blink_state = 0xffu;
	eng::u32 tick = 0u;
	eng::Sprite texts {};
	eng::Sprite digits {};

	void enter(auto& app) {
		phase = 0u;
		blink_state = 0xffu;
		tick = 0u;
		texts = app.assets().sprite("texts");
		digits = app.assets().sprite("digits");
		app.stop_music();
		if (!victory) {
			(void)app.play_sfx("gameover");
		}
	}

	void update(auto& app) {
		++tick;
		const auto& in = app.input();
		const bool fire = in.pad0.fire || in.pad1.fire || in.mouse.left_button;
		if ((tick > 60u && fire) || tick >= 600u) {
			if (title != nullptr) {
				(void)app.set_scene(*title);
			}
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			if (phase == 0u) {
				(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
				(void)s.fill_box(eng::Box {0, 88, kWidth, 2u}, 9u);
				(void)s.fill_box(eng::Box {0, 136, kWidth, 2u}, 10u);
				(void)s.fill_box(eng::Box {0, 168, kWidth, 2u}, 9u);
			} else if (phase == 1u) {
				if (texts.valid()) {
					(void)s.sprite(texts, victory ? 128 : 120, 104, victory ? kTxtYouWin : kTxtGameOver);
				}
			} else if (phase == 2u) {
				if (texts.valid()) {
					(void)s.sprite(texts, victory ? 96 : 68, 120, victory ? kTxtAllClear : kTxtBallLost);
				}
			} else {
				if (texts.valid()) {
					(void)s.sprite(texts, 112, 148, kTxtScoreLabel);
				}
				draw_number6(s, digits, 160, 148, state != nullptr ? state->score : 0u);
			}
			++phase;
		} else {
			const eng::u8 on = ((tick / 25u) % 2u) == 0u ? 1u : 0u;
			if (on != blink_state) {
				if (texts.valid()) {
					(void)s.sprite(texts, 80, 192, on != 0u ? kTxtReturnOn : kTxtReturnOff);
				}
				blink_state = on;
			}
		}
		app.present();
	}
};

/// Escena de juego: los 3 niveles, física de la bola, ladrillos, power-up y HUD.
struct PlayScene : eng::Scene {
	OverScene* over = nullptr;
	GameState* state = nullptr;

	eng::Tilemap levels {};
	eng::Sprite bricks_sprite {};
	eng::Sprite paddle_sprite {};
	eng::Sprite wide_sprite {};
	eng::Sprite ball_sprite {};
	eng::Sprite powerup_sprite {};
	eng::Sprite digits {};
	eng::Sprite hud_labels {};

	eng::u8 cells[kCols * kRows] {};
	eng::u8 phase = 0u; // 0 fondo, 1+2 ladrillos y sprites iniciales, 3 HUD, 4 dinámico
	eng::u8 level = 0u;
	eng::u16 ticks = 0u;

	eng::s16 paddle_x = 144;
	eng::s16 prev_paddle_x = 144;
	eng::s16 prev_paddle_w = kPaddleW;

	eng::s32 ball_x = 0; // centro en 1/16 px
	eng::s32 ball_y = 0;
	eng::s32 ball_vx = 0;
	eng::s32 ball_vy = 0;
	eng::s16 prev_ball_x = 0; // posición de dibujo (esquina del sprite 16x16)
	eng::s16 prev_ball_y = 0;
	eng::u8 prev_ball_frame = 0u;
	bool ball_drawn = false;
	bool attached = true;
	eng::s8 launch_dir = 1;
	eng::s16 pause = 0;

	eng::u16 power_timer = 0u;
	bool powerup_active = false;
	eng::s32 pu_y = 0; // centro en 1/16 px
	eng::s16 pu_x = 0; // centro en px
	eng::s16 prev_pu_x = 0;
	eng::s16 prev_pu_y = 0;
	eng::u8 prev_pu_frame = 0u;
	bool pu_drawn = false;

	eng::u8 bricks_left = 0u;
	eng::u16 destroyed = 0u;
	eng::u8 dirty_count = 0u;
	eng::u8 dirty_col[8] {};
	eng::u8 dirty_row[8] {};
	bool hud_dirty = true;
	eng::u32 hud_score = ~0u;
	eng::u8 hud_lives = 255u;
	eng::u8 hud_level = 255u;
	eng::u16 idle = 0u;
	bool auto_mode = false;

	[[nodiscard]] eng::s16 paddle_width() const noexcept {
		return power_timer > 0u ? kPaddleWideW : kPaddleW;
	}

	[[nodiscard]] eng::s32 ball_speed() const noexcept {
		eng::s32 sp = 48 + static_cast<eng::s32>(level) * 5 + static_cast<eng::s32>(destroyed / 8u);
		if (sp > 72) sp = 72;
		return sp;
	}

	void enter(auto& app) {
		bricks_sprite = app.assets().sprite("bricks");
		paddle_sprite = app.assets().sprite("paddle");
		wide_sprite = app.assets().sprite("paddle_wide");
		ball_sprite = app.assets().sprite("ball");
		powerup_sprite = app.assets().sprite("powerup");
		digits = app.assets().sprite("digits");
		hud_labels = app.assets().sprite("hud_labels");
		levels = app.assets().tileset("levels");
		(void)app.play_music("theme");
		if (state != nullptr && state->level > 2u) {
			state->level = 0u;
		}
		start_level(state != nullptr ? state->level : 0u);
	}

	void start_level(eng::u8 lv) {
		level = lv;
		if (state != nullptr) {
			state->level = lv;
		}
		bricks_left = 0u;
		destroyed = 0u;
		for (eng::u8 r = 0u; r < kRows; ++r) {
			for (eng::u8 c = 0u; c < kCols; ++c) {
				eng::u8 id = 0u;
				if (levels.valid()) {
					id = static_cast<eng::u8>(levels.tile_at(c, static_cast<eng::u16>(lv) * kRows + r));
				}
				cells[r * kCols + c] = id;
				if (id != 0u) {
					++bricks_left;
				}
			}
		}
		paddle_x = 144;
		prev_paddle_x = 144;
		prev_paddle_w = kPaddleW;
		power_timer = 0u;
		powerup_active = false;
		pu_drawn = false;
		attached = true;
		ball_vx = 0;
		ball_vy = 0;
		pause = 30;
		sync_ball_to_paddle();
		dirty_count = 0u;
		hud_dirty = true;
		hud_score = ~0u;
		hud_lives = 255u;
		hud_level = 255u;
		phase = 0u;
		ticks = 0u;
		idle = 0u;
		auto_mode = false;
	}

	void sync_ball_to_paddle() {
		ball_x = static_cast<eng::s32>(paddle_x + paddle_width() / 2) * 16;
		ball_y = static_cast<eng::s32>(kPaddleY - kBallHalf) * 16;
	}

	void launch() {
		const eng::s32 sp = ball_speed();
		const eng::s32 idx = 3 * static_cast<eng::s32>(launch_dir);
		ball_vx = (sp * kSinQ8[idx + 6]) >> 8;
		ball_vy = -((sp * kCosQ8[idx + 6]) >> 8);
		if (ball_vy > -1) {
			ball_vy = -1;
		}
		attached = false;
		launch_dir = static_cast<eng::s8>(-launch_dir);
	}

	void bounce_from_paddle() {
		const eng::s32 pw = static_cast<eng::s32>(paddle_width());
		const eng::s32 center = static_cast<eng::s32>(paddle_x) * 16 + (pw * 16) / 2;
		const eng::s32 half = (pw * 16) / 2;
		const eng::s32 rel = ball_x - center;
		eng::s32 r = (rel * 8) / half; // -8..8 (1/8 de la semianchura)
		if (r < -8) r = -8;
		if (r > 8) r = 8;
		eng::s32 idx = (r * 6) / 8; // -6..6
		if (idx >= -1 && idx <= 1) {
			idx = rel < 0 ? -2 : 2;
		}
		const eng::s32 sp = ball_speed();
		ball_vx = (sp * kSinQ8[idx + 6]) >> 8;
		ball_vy = -((sp * kCosQ8[idx + 6]) >> 8);
		if (ball_vy > -1) {
			ball_vy = -1;
		}
	}

	void hit_brick(auto& app, eng::u8 c, eng::u8 r, eng::u8 id) {
		eng::u8 next = 0u;
		eng::u32 points = 10u;
		if (id == 5u) {
			points = 50u;
		} else if (id == 6u) {
			next = 7u;
			points = 20u;
		} else if (id == 7u) {
			points = 20u;
		} else if (id == 8u) {
			next = 9u;
			points = 30u;
		} else if (id == 9u) {
			next = 10u;
			points = 30u;
		} else if (id >= 10u) {
			points = 30u;
		}
		cells[r * kCols + c] = next;
		if (dirty_count < 8u) {
			dirty_col[dirty_count] = c;
			dirty_row[dirty_count] = r;
			++dirty_count;
		}
		if (next == 0u) {
			if (bricks_left > 0u) {
				--bricks_left;
			}
			++destroyed;
		}
		if (state != nullptr) {
			state->score += points;
		}
		hud_dirty = true;
		(void)app.play_sfx("brick");
		if (id == 5u && !powerup_active) {
			powerup_active = true;
			pu_x = static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(c) * kCell + kCell / 2);
			pu_y = static_cast<eng::s32>(kFieldY + static_cast<eng::s16>(r) * kCell + kCell / 2) * 16;
		}
	}

	void ball_lost(auto& app) {
		attached = true;
		ball_vx = 0;
		ball_vy = 0;
		powerup_active = false;
		if (state != nullptr) {
			if (state->lives > 0u) {
				--state->lives;
			}
			hud_dirty = true;
			if (state->lives == 0u) {
				if (over != nullptr) {
					over->victory = false;
					(void)app.set_scene(*over);
				}
				return;
			}
		}
		pause = 40;
		sync_ball_to_paddle();
	}

	bool step_ball(auto& app, eng::s32 dx, eng::s32 dy) {
		const eng::s32 old_x = ball_x;
		const eng::s32 old_y = ball_y;
		ball_x += dx;
		ball_y += dy;
		const eng::s32 half = kBallHalf * 16;
		if (ball_x - half < static_cast<eng::s32>(kLeftWall) * 16) {
			ball_x = static_cast<eng::s32>(kLeftWall) * 16 + half;
			ball_vx = -ball_vx;
			(void)app.play_sfx("bounce");
		}
		if (ball_x + half > static_cast<eng::s32>(kRightWall) * 16) {
			ball_x = static_cast<eng::s32>(kRightWall) * 16 - half;
			ball_vx = -ball_vx;
			(void)app.play_sfx("bounce");
		}
		if (ball_y - half < static_cast<eng::s32>(kTopWall) * 16) {
			ball_y = static_cast<eng::s32>(kTopWall) * 16 + half;
			ball_vy = -ball_vy;
			(void)app.play_sfx("bounce");
		}
		const eng::s32 paddle_top = static_cast<eng::s32>(kPaddleY) * 16;
		const eng::s32 pw = static_cast<eng::s32>(paddle_width());
		if (ball_vy > 0 && ball_y + half >= paddle_top && old_y + half <= paddle_top) {
			const eng::s32 cx = ball_x >> 4;
			if (cx >= static_cast<eng::s32>(paddle_x) - 2 &&
			    cx <= static_cast<eng::s32>(paddle_x) + pw + 2) {
				ball_y = paddle_top - half;
				bounce_from_paddle();
				(void)app.play_sfx("bounce");
				return false;
			}
		}
		const eng::s32 left = (ball_x - half) >> 4;
		const eng::s32 right = (ball_x + half - 1) >> 4;
		const eng::s32 top = (ball_y - half) >> 4;
		const eng::s32 bottom = (ball_y + half - 1) >> 4;
		if (right >= kFieldX && left < kFieldX + kCols * kCell && bottom >= kFieldY &&
		    top < kFieldY + kRows * kCell) {
			eng::s32 c0 = (left - kFieldX) >> 4;
			eng::s32 c1 = (right - kFieldX) >> 4;
			eng::s32 r0 = (top - kFieldY) >> 4;
			eng::s32 r1 = (bottom - kFieldY) >> 4;
			if (c0 < 0) c0 = 0;
			if (r0 < 0) r0 = 0;
			if (c1 > static_cast<eng::s32>(kCols) - 1) c1 = kCols - 1;
			if (r1 > static_cast<eng::s32>(kRows) - 1) r1 = kRows - 1;
			bool hit = false;
			for (eng::s32 r = r0; r <= r1 && !hit; ++r) {
				for (eng::s32 c = c0; c <= c1 && !hit; ++c) {
					const eng::u8 id = cells[r * kCols + c];
					if (id == 0u) {
						continue;
					}
					const eng::s32 bl = (kFieldX + c * kCell) * 16;
					const eng::s32 bt = (kFieldY + r * kCell) * 16;
					const eng::s32 br = bl + kCell * 16;
					const eng::s32 bb = bt + kCell * 16;
					if (old_y + half <= bt) {
						ball_y = bt - half;
						ball_vy = -ball_vy;
					} else if (old_y - half >= bb) {
						ball_y = bb + half;
						ball_vy = -ball_vy;
					} else if (old_x + half <= bl) {
						ball_x = bl - half;
						ball_vx = -ball_vx;
					} else if (old_x - half >= br) {
						ball_x = br + half;
						ball_vx = -ball_vx;
					} else {
						ball_vy = -ball_vy;
					}
					hit_brick(app, static_cast<eng::u8>(c), static_cast<eng::u8>(r), id);
					hit = true;
				}
			}
		}
		if (ball_y - half > static_cast<eng::s32>(kLostY) * 16) {
			ball_lost(app);
			return true;
		}
		return false;
	}

	void update(auto& app) {
		const auto& in = app.input();
		const bool fire = in.pad0.fire || in.pad1.fire || in.mouse.left_button;
		const bool human = fire || in.pad0.left || in.pad0.right || in.pad1.left ||
				   in.pad1.right || in.mouse.dx != 0 || in.mouse.dy != 0;
		if (human) {
			idle = 0u;
			auto_mode = false;
		} else if (idle < 4000u) {
			++idle;
			if (idle >= 200u) {
				auto_mode = true;
			}
		}
		if (power_timer > 0u) {
			--power_timer;
		}
		const eng::s16 pw = paddle_width();
		const eng::s16 max_x = static_cast<eng::s16>(kRightWall - pw);
		if (auto_mode) {
			// Modo demo: solo mueve el paddle mientras la bola baja, hacia el punto de caída
			// previsto, con paso de 8 px y zona muerta de 6 px (menos redibujados de paddle
			// por frame que perseguir la bola siempre, que agotaba el margen con música).
			if (!attached && ball_vy > 0) {
				const eng::s32 dy = static_cast<eng::s32>(kPaddleY - kBallHalf) * 16 - ball_y;
				eng::s32 target_fp = ball_x;
				if (dy > 0) {
					target_fp = ball_x + (ball_vx * dy) / ball_vy;
				}
				eng::s16 target = static_cast<eng::s16>((target_fp >> 4) - (pw / 2));
				target = eng::util::clamp<eng::s16>(target, kLeftWall, max_x);
				if (paddle_x < target - 6) {
					paddle_x = static_cast<eng::s16>(paddle_x + 8);
				} else if (paddle_x > target + 6) {
					paddle_x = static_cast<eng::s16>(paddle_x - 8);
				}
			}
		} else {
			if (in.pad0.left || in.pad1.left) {
				paddle_x = static_cast<eng::s16>(paddle_x - 4);
			}
			if (in.pad0.right || in.pad1.right) {
				paddle_x = static_cast<eng::s16>(paddle_x + 4);
			}
			paddle_x = static_cast<eng::s16>(paddle_x + in.mouse.dx);
		}
		paddle_x = eng::util::clamp<eng::s16>(paddle_x, kLeftWall, max_x);

		if (pause > 0) {
			--pause;
		}
		if (powerup_active) {
			pu_y += 24; // 1,5 px/frame en 1/16 px
			const eng::s16 py = static_cast<eng::s16>(pu_y >> 4);
			const eng::s32 pw_now = static_cast<eng::s32>(paddle_width());
			if (py + 4 >= kPaddleY && py - 4 <= kPaddleY + kPaddleH &&
			    pu_x + 6 >= paddle_x && pu_x - 6 <= static_cast<eng::s32>(paddle_x) + pw_now) {
				powerup_active = false;
				power_timer = kPowerFrames;
				if (state != nullptr) {
					state->score += 100u;
				}
				hud_dirty = true;
				const eng::s16 new_max = static_cast<eng::s16>(kRightWall - paddle_width());
				if (paddle_x > new_max) {
					paddle_x = new_max;
				}
				(void)app.play_sfx("powerup_sfx");
			} else if (py > 252) {
				powerup_active = false;
			}
		}

		if (attached) {
			sync_ball_to_paddle();
			if (pause == 0 && (fire || (auto_mode && (ticks % 20u) == 0u))) {
				launch();
			}
		} else {
			const eng::s32 sx = ball_vx / 4;
			const eng::s32 sy = ball_vy / 4;
			const eng::s32 lx = ball_vx - 3 * sx;
			const eng::s32 ly = ball_vy - 3 * sy;
			for (eng::u8 i = 0u; i < 4u; ++i) {
				if (step_ball(app, i == 3u ? lx : sx, i == 3u ? ly : sy)) {
					break;
				}
			}
			if (attached) {
				return;
			}
			if (bricks_left == 0u) {
				if (level < 2u) {
					start_level(static_cast<eng::u8>(level + 1u));
					return;
				}
				if (over != nullptr) {
					over->victory = true;
					(void)app.set_scene(*over);
				}
				return;
			}
		}
		++ticks;
	}

	void draw_background(eng::Screen& s) {
		(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
		(void)s.fill_box(eng::Box {0, 16, kWidth, 8u}, 1u);
		(void)s.fill_box(eng::Box {0, 15, kWidth, 1u}, 10u);
		(void)s.fill_box(eng::Box {0, 17, 12u, 239u}, 8u);
		(void)s.fill_box(eng::Box {308, 17, 12u, 239u}, 8u);
		(void)s.fill_box(eng::Box {11, 17, 1u, 239u}, 9u);
		(void)s.fill_box(eng::Box {308, 17, 1u, 239u}, 9u);
	}

	void draw_brick_rows(eng::Screen& s, eng::u8 r0, eng::u8 r1) {
		if (!bricks_sprite.valid()) {
			return;
		}
		for (eng::u8 r = r0; r < r1; ++r) {
			for (eng::u8 c = 0u; c < kCols; ++c) {
				const eng::u8 id = cells[r * kCols + c];
				if (id == 0u) {
					continue;
				}
				(void)s.sprite(bricks_sprite,
					       static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(c) * kCell),
					       static_cast<eng::s16>(kFieldY + static_cast<eng::s16>(r) * kCell), id);
			}
		}
	}

	void draw_hud(eng::Screen& s) {
		const eng::u32 score = state != nullptr ? state->score : 0u;
		const eng::u8 lives = state != nullptr ? state->lives : 0u;
		if (score != hud_score) {
			if (hud_score == ~0u) {
				draw_number6(s, digits, 64, 4, score);
			} else {
				eng::u32 a = hud_score;
				eng::u32 b = score;
				for (eng::u8 i = 0u; i < 6u; ++i) {
					const eng::u8 da = static_cast<eng::u8>(a % 10u);
					const eng::u8 db = static_cast<eng::u8>(b % 10u);
					if (da != db) {
						draw_digit(s, digits, static_cast<eng::s16>(104 - static_cast<eng::s16>(i) * 8), 4, db);
					}
					a /= 10u;
					b /= 10u;
				}
			}
			hud_score = score;
		}
		if (level != hud_level) {
			draw_digit(s, digits, 184, 4, static_cast<eng::u8>(level + 1u));
			hud_level = level;
		}
		if (lives != hud_lives) {
			draw_digit(s, digits, 288, 4, lives);
			hud_lives = lives;
		}
	}

	// Restaura un rectángulo del área de juego al color de fondo (0) y redibuja los ladrillos
	// que lo solapen (los sprites móviles llevan márgenes transparentes que no deben tocar muros).
	void restore_rect(eng::Screen& s, eng::s16 x, eng::s16 y, eng::s16 w, eng::s16 h) {
		eng::s32 x0 = x;
		eng::s32 y0 = y;
		eng::s32 x1 = static_cast<eng::s32>(x) + w;
		eng::s32 y1 = static_cast<eng::s32>(y) + h;
		if (x0 < kLeftWall) x0 = kLeftWall;
		if (y0 < kTopWall) y0 = kTopWall;
		if (x1 > kRightWall) x1 = kRightWall;
		if (y1 > kHeight) y1 = kHeight;
		if (x1 <= x0 || y1 <= y0) {
			return;
		}
		(void)s.clear_box(eng::Box {static_cast<eng::s16>(x0), static_cast<eng::s16>(y0),
					    static_cast<eng::u16>(x1 - x0), static_cast<eng::u16>(y1 - y0)});
		if (!bricks_sprite.valid() || x1 <= kFieldX || x0 >= kFieldX + kCols * kCell ||
		    y1 <= kFieldY || y0 >= kFieldY + kRows * kCell) {
			return;
		}
		eng::s32 c0 = (x0 - kFieldX) >> 4;
		eng::s32 c1 = (x1 - 1 - kFieldX) >> 4;
		eng::s32 r0 = (y0 - kFieldY) >> 4;
		eng::s32 r1 = (y1 - 1 - kFieldY) >> 4;
		if (c0 < 0) c0 = 0;
		if (r0 < 0) r0 = 0;
		if (c1 > static_cast<eng::s32>(kCols) - 1) c1 = kCols - 1;
		if (r1 > static_cast<eng::s32>(kRows) - 1) r1 = kRows - 1;
		for (eng::s32 r = r0; r <= r1; ++r) {
			for (eng::s32 c = c0; c <= c1; ++c) {
				const eng::u8 id = cells[r * kCols + c];
				if (id != 0u) {
					(void)s.sprite(bricks_sprite, static_cast<eng::s16>(kFieldX + c * kCell),
						       static_cast<eng::s16>(kFieldY + r * kCell), id);
				}
			}
		}
	}

	void draw_paddle(eng::Screen& s, eng::s16 pw) {
		const eng::Sprite& ps = pw == kPaddleWideW ? wide_sprite : paddle_sprite;
		if (ps.valid()) {
			(void)s.sprite(ps, paddle_x, kPaddleY, 0u);
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			// Arranque/transición de nivel repartido en frames de ≤ ~45 jobs (cada frame
			// entra en el presupuesto de 50 Hz; no hay picos de 2 campos al entrar).
			if (phase == 0u) {
				draw_background(s);
			} else if (phase == 1u) {
				draw_brick_rows(s, 0u, 5u);
			} else if (phase == 2u) {
				draw_brick_rows(s, 5u, kRows);
				const eng::s16 pw = paddle_width();
				draw_paddle(s, pw);
				prev_paddle_x = paddle_x;
				prev_paddle_w = pw;
				if (ball_sprite.valid()) {
					const eng::s16 bx = static_cast<eng::s16>((ball_x >> 4) - kBallDraw);
					const eng::s16 by = static_cast<eng::s16>((ball_y >> 4) - kBallDraw);
					(void)s.sprite(ball_sprite, bx, by, 0u);
					prev_ball_x = bx;
					prev_ball_y = by;
					prev_ball_frame = 0u;
					ball_drawn = true;
				}
				pu_drawn = false;
			} else {
				if (hud_labels.valid()) {
					(void)s.sprite(hud_labels, 0, 4, 0u);
				}
				draw_hud(s);
				hud_dirty = false;
			}
			++phase;
			app.present();
			return;
		}

		// Fase dinámica: (1) celdas de ladrillo cambiadas.
		for (eng::u8 i = 0u; i < dirty_count; ++i) {
			const eng::s16 x = static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(dirty_col[i]) * kCell);
			const eng::s16 y = static_cast<eng::s16>(kFieldY + static_cast<eng::s16>(dirty_row[i]) * kCell);
			(void)s.clear_box(eng::Box {x, y, static_cast<eng::u16>(kCell), static_cast<eng::u16>(kCell)});
			const eng::u8 id = cells[dirty_row[i] * kCols + dirty_col[i]];
			if (id != 0u && bricks_sprite.valid()) {
				(void)s.sprite(bricks_sprite, x, y, id);
			}
		}
		dirty_count = 0u;

		// (2) estado nuevo de los objetos dinámicos y qué cambió.
		const eng::s16 pw = paddle_width();
		const bool paddle_moved = paddle_x != prev_paddle_x || pw != prev_paddle_w;
		const eng::s16 bx = static_cast<eng::s16>((ball_x >> 4) - kBallDraw);
		const eng::s16 by = static_cast<eng::s16>((ball_y >> 4) - kBallDraw);
		const eng::u8 bframe = attached ? 0u : static_cast<eng::u8>((ticks >> 2u) & 1u);
		const bool ball_ok = ball_sprite.valid();
		const bool ball_changed = ball_ok &&
					  (!ball_drawn || bx != prev_ball_x || by != prev_ball_y ||
					   bframe != prev_ball_frame);
		const eng::s16 px = static_cast<eng::s16>(pu_x - kBallDraw);
		const eng::s16 py = static_cast<eng::s16>((pu_y >> 4) - kBallDraw);
		const eng::u8 pframe = static_cast<eng::u8>((ticks >> 3u) & 1u);
		const bool pu_ok = powerup_active && powerup_sprite.valid();
		const bool pu_changed = pu_ok && (!pu_drawn || px != prev_pu_x || py != prev_pu_y ||
						  pframe != prev_pu_frame);

		// (3) restaurar posiciones anteriores de lo que cambia o desaparece.
		if (paddle_moved) {
			restore_rect(s, prev_paddle_x, kPaddleY, prev_paddle_w, kPaddleH);
		}
		if (ball_changed && ball_drawn) {
			// Solo el núcleo visible 8x8 de la bola (los márgenes 16x16 del sprite son transparentes).
			const eng::s16 x0 = static_cast<eng::s16>(prev_ball_x + kBallDraw - kBallHalf);
			const eng::s16 y0 = static_cast<eng::s16>(prev_ball_y + kBallDraw - kBallHalf);
			const eng::s16 x1 = static_cast<eng::s16>(x0 + kBallHalf * 2);
			const eng::s16 y1 = static_cast<eng::s16>(y0 + kBallHalf * 2);
			bool covered = bricks_sprite.valid() && x0 >= kFieldX &&
				       x1 <= kFieldX + kCols * kCell && y0 >= kFieldY &&
				       y1 <= kFieldY + kRows * kCell;
			eng::s32 c0 = 0;
			eng::s32 c1 = -1;
			eng::s32 r0 = 0;
			eng::s32 r1 = -1;
			if (covered) {
				c0 = (x0 - kFieldX) >> 4;
				c1 = (x1 - 1 - kFieldX) >> 4;
				r0 = (y0 - kFieldY) >> 4;
				r1 = (y1 - 1 - kFieldY) >> 4;
				for (eng::s32 r = r0; r <= r1 && covered; ++r) {
					for (eng::s32 c = c0; c <= c1 && covered; ++c) {
						if (cells[r * kCols + c] == 0u) {
							covered = false;
						}
					}
				}
			}
			if (covered) {
				// Toda la caja de la bola está sobre ladrillos vivos: redibujar esos ladrillos
				// (su cookie-cut opaco cubre los píxeles de la bola) sin clear por planos.
				for (eng::s32 r = r0; r <= r1; ++r) {
					for (eng::s32 c = c0; c <= c1; ++c) {
						const eng::u8 id = cells[r * kCols + c];
						(void)s.sprite(bricks_sprite, static_cast<eng::s16>(kFieldX + c * kCell),
							       static_cast<eng::s16>(kFieldY + r * kCell), id);
					}
				}
			} else {
				restore_rect(s, x0, y0, static_cast<eng::s16>(kBallHalf * 2),
					     static_cast<eng::s16>(kBallHalf * 2));
			}
		}
		if (pu_drawn && !pu_ok) {
			restore_rect(s, static_cast<eng::s16>(prev_pu_x + 2), static_cast<eng::s16>(prev_pu_y + 4), 12, 8);
			pu_drawn = false;
		} else if (pu_changed && pu_drawn) {
			restore_rect(s, static_cast<eng::s16>(prev_pu_x + 2), static_cast<eng::s16>(prev_pu_y + 4), 12, 8);
		}

		// (4) dibujar lo que cambió.
		if (pu_changed) {
			(void)s.sprite(powerup_sprite, px, py, pframe);
			prev_pu_x = px;
			prev_pu_y = py;
			prev_pu_frame = pframe;
			pu_drawn = true;
		}
		if (ball_changed) {
			(void)s.sprite(ball_sprite, bx, by, bframe);
			prev_ball_x = bx;
			prev_ball_y = by;
			prev_ball_frame = bframe;
			ball_drawn = true;
		}
		if (paddle_moved) {
			draw_paddle(s, pw);
			prev_paddle_x = paddle_x;
			prev_paddle_w = pw;
		}

		if (hud_dirty) {
			draw_hud(s);
			hud_dirty = false;
		}
		app.present();
	}
};

/// Escena de título: fondo a bandas, logo sprite, panel con textos y "PRESS FIRE" parpadeante.
struct TitleScene : eng::Scene {
	PlayScene* play = nullptr;
	OverScene* over = nullptr;
	GameState* state = nullptr;
	eng::Sprite logo {};
	eng::Sprite texts {};
	eng::u8 phase = 0u;
	eng::u8 blink_state = 0xffu;
	eng::u32 tick = 0u;

	void enter(auto& app) {
		phase = 0u;
		blink_state = 0xffu;
		tick = 0u;
		logo = app.assets().sprite("logo");
		texts = app.assets().sprite("texts");
		if (state != nullptr) {
			state->score = 0u;
			state->lives = 3u;
			state->level = 0u;
		}
		(void)app.play_music("theme");
	}

	void update(auto& app) {
		++tick;
		const auto& in = app.input();
		const bool fire = in.pad0.fire || in.pad1.fire || in.mouse.left_button;
		if ((tick > 30u && fire) || tick >= 300u) {
			if (play != nullptr) {
				(void)app.set_scene(*play);
			}
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			// Fondo repartido en 4 frames de ≤ ~35 jobs (sin picos de 2 campos al entrar).
			if (phase == 0u) {
				(void)s.fill_box(eng::Box {0, 0, kWidth, 48u}, 0u);
				(void)s.fill_box(eng::Box {0, 48, kWidth, 40u}, 1u);
				(void)s.fill_box(eng::Box {0, 88, kWidth, 40u}, 2u);
				(void)s.fill_box(eng::Box {0, 128, kWidth, 40u}, 3u);
				(void)s.fill_box(eng::Box {0, 168, kWidth, 40u}, 4u);
				(void)s.fill_box(eng::Box {0, 208, kWidth, 48u}, 5u);
			} else if (phase == 1u) {
				(void)s.fill_box(eng::Box {0, 0, 10u, kHeight}, 8u);
				(void)s.fill_box(eng::Box {310, 0, 10u, kHeight}, 8u);
				(void)s.fill_box(eng::Box {10, 0, 1u, kHeight}, 10u);
				(void)s.fill_box(eng::Box {309, 0, 1u, kHeight}, 10u);
				(void)s.fill_box(eng::Box {24, 112, 272u, 108u}, 0u);
			} else if (phase == 2u) {
				(void)s.fill_box(eng::Box {24, 112, 272u, 1u}, 10u);
				(void)s.fill_box(eng::Box {24, 219, 272u, 1u}, 10u);
				(void)s.fill_box(eng::Box {24, 112, 1u, 108u}, 9u);
				(void)s.fill_box(eng::Box {295, 112, 1u, 108u}, 9u);
				if (logo.valid()) {
					(void)s.sprite(logo, 64, 52, 0u);
				}
			} else if (texts.valid()) {
				(void)s.sprite(texts, 64, 124, kTxtTitle1);
				(void)s.sprite(texts, 80, 148, kTxtTitle2);
			}
			++phase;
		} else {
			const eng::u8 on = ((tick / 25u) % 2u) == 0u ? 1u : 0u;
			if (on != blink_state) {
				if (texts.valid()) {
					(void)s.sprite(texts, 80, 180, on != 0u ? kTxtStartOn : kTxtStartOff);
				}
				blink_state = on;
			}
		}
		app.present();
	}
};

/// Juego completo: *composition root* que enlaza las escenas y empuja el título.
struct ArkanoidGame {
	GameState state {};
	PlayScene play {};
	OverScene over {};
	TitleScene title {};

	void init(auto& app) {
		title.play = &play;
		title.over = &over;
		title.state = &state;
		play.over = &over;
		play.state = &state;
		over.title = &title;
		over.state = &state;
		(void)app.define_sfx("bounce");
		(void)app.define_sfx("brick");
		(void)app.define_sfx("powerup_sfx");
		(void)app.define_sfx("gameover");
		(void)app.push_scene(title);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = kPlanes;
	display.name = "ARKANOID";
	display.number = 700u;
	display.version_major = 1u;
	display.version_minor = 0u;
	for (eng::u8 i = 0u; i < 32u; ++i) {
		display.palette.color[i] = kPalette[i];
	}
	ArkanoidGame game {};
	return eng::run_game(game, display);
}
