// 701 PONG - segundo juego real D-only (ademas de 700_arkanoid).
//
// Unico include del engine: <eng/api/game_api.hpp>. Usa escenas, Screen (boxes, sprites,
// texto por palabras y scroll de bitmaps), SpriteLayer/Anim, Projectiles, Collision,
// GameAssets, input, efectos de paleta y salida ordenada (Escape -> request_stop).
// No nombra backend, registros, Copper, Blitter ni INCBIN.

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::s16 kWidth = 320;
constexpr eng::s16 kHeight = 256;
constexpr eng::s16 kBall = 8;
constexpr eng::s16 kPaddleW = 16;
constexpr eng::s16 kPaddleH = 24;
constexpr eng::s16 kLeftX = 16;
constexpr eng::s16 kRightX = 288;
constexpr eng::s16 kTop = 32;
constexpr eng::s16 kBottom = 208;
constexpr eng::s16 kPaddleMin = 32;
constexpr eng::s16 kPaddleMax = 180;
constexpr eng::u8 kLives = 3u;

constexpr eng::u8 kBallFrames[4] = {0u, 1u, 2u, 3u};
constexpr eng::u8 kBallDurations[4] = {4u, 4u, 4u, 4u};
constexpr eng::u8 kBoltFrames[2] = {0u, 1u};
constexpr eng::u8 kBoltDurations[2] = {3u, 3u};

// Tabla de rebote de pala: 7 direcciones Q8 (256 = 1 px/frame) de arriba a abajo.
constexpr eng::s16 kPadVx[7] = {512, 560, 608, 640, 608, 560, 512};
constexpr eng::s16 kPadVy[7] = {-560, -400, -224, 0, 224, 400, 560};

struct GameState {
	eng::u8 lives = kLives;
	eng::Bitmap bg {};
	eng::Sprite ball {};
	eng::Sprite paddle_cyan {};
	eng::Sprite paddle_orange {};
	eng::Sprite bolt {};
	eng::Sprite lives_sprite {};
};

struct OverScene;struct PlayScene : eng::Scene {
	OverScene* over = nullptr;
	GameState* state = nullptr;

	eng::s16 left_y = 112;
	eng::s16 right_y = 112;
	eng::s16 left_vy = 0;
	eng::s16 right_vy = 0;
	eng::s32 ball_x_q = 156 << 8;
	eng::s32 ball_y_q = 120 << 8;
	eng::s16 ball_vx_q = 576;
	eng::s16 ball_vy_q = 192;
	eng::u16 fire_cd = 0u;
	eng::u16 ai_fire_cd = 40u;
	eng::u16 left_stun = 0u;
	eng::u16 right_stun = 0u;
	bool auto_mode = true;
	bool serve_left = false;
	bool drawn = false;
	bool text_drawn = false;
	bool pips_drawn = false;
	eng::s16 prev_left_y = 112;
	eng::s16 prev_right_y = 112;
	eng::u8 prev_left_frame = 0u;
	eng::u8 prev_right_frame = 0u;
	eng::s16 prev_ball_x = 156;
	eng::s16 prev_ball_y = 120;
	eng::u8 prev_lives = 0u;
	eng::u32 prev_bolt_mask = 0u;
	eng::s16 prev_bolt_x[32] {};
	eng::s16 prev_bolt_y[32] {};
	eng::Projectiles shots {};
	eng::SpriteLayer bolts {};
	eng::Anim ball_anim {};
	eng::Anim bolt_anim {};

	static eng::Box ball_box(eng::s16 x, eng::s16 y) noexcept {
		return eng::Box {x, y, static_cast<eng::u16>(kBall), static_cast<eng::u16>(kBall)};
	}
	static eng::Box paddle_box(eng::s16 x, eng::s16 y) noexcept {
		return eng::Box {x, y, static_cast<eng::u16>(kPaddleW), static_cast<eng::u16>(kPaddleH)};
	}

	void enter(auto& app) {
		(void)app;
		if (state != nullptr && state->lives == 0u) state->lives = kLives;
		left_y = right_y = 112;
		left_vy = right_vy = 0;
		ball_x_q = 156 << 8;
		ball_y_q = 120 << 8;
		ball_vx_q = 576;
		ball_vy_q = 192;
		fire_cd = 100u;
		ai_fire_cd = 120u;
		left_stun = right_stun = 0u;
		auto_mode = true;
		serve_left = false;
		drawn = false;
		text_drawn = false;
		pips_drawn = false;
		prev_left_frame = 0u;
		prev_right_frame = 0u;
		prev_bolt_mask = 0u;
		for (eng::u8 i = 0u; i < 32u; ++i) {
			prev_bolt_x[i] = 0;
			prev_bolt_y[i] = 0;
		}
		shots.clear();
		bolts.clear();
		ball_anim.frames = eng::Span<const eng::u8> {kBallFrames};
		ball_anim.durations = eng::Span<const eng::u8> {kBallDurations};
		ball_anim.loop = true;
		ball_anim.reset();
		bolt_anim.frames = eng::Span<const eng::u8> {kBoltFrames};
		bolt_anim.durations = eng::Span<const eng::u8> {kBoltDurations};
		bolt_anim.loop = true;
		bolt_anim.reset();
	}

	void reset_ball(eng::s16 dir) noexcept {
		ball_x_q = 156 << 8;
		ball_y_q = 120 << 8;
		ball_vx_q = dir >= 0 ? 576 : -576;
		ball_vy_q = serve_left ? -192 : 192;
		serve_left = !serve_left;
		ball_anim.reset();
	}

	void bounce_paddle(bool right_paddle, eng::Box pbox, eng::s16 pvel, eng::s16 by) noexcept {
		const eng::s16 off = static_cast<eng::s16>((by + 4) - (pbox.y + kPaddleH / 2));
		const eng::s16 clamped = eng::util::clamp<eng::s16>(off, -15, 15);
		const eng::s16 idx = static_cast<eng::s16>((clamped + 15) / 5);
		const eng::s16 kick = eng::util::clamp<eng::s16>(static_cast<eng::s16>(pvel * 48), -128, 128);
		const eng::s16 vx = kPadVx[idx];
		const eng::s16 vy = kPadVy[idx] + kick;
		ball_vx_q = static_cast<eng::s16>(right_paddle ? -vx : vx);
		ball_vy_q = eng::util::clamp<eng::s16>(vy, -640, 640);
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		++fire_cd;
		++ai_fire_cd;
		if (left_stun > 0u) --left_stun;
		if (right_stun > 0u) --right_stun;

		const bool human = in.pad0.up || in.pad0.down || in.pad0.fire ||
				   in.pad1.up || in.pad1.down || in.pad1.fire || in.mouse.dx != 0 ||
				   in.mouse.dy != 0 || in.mouse.left_button ||
				   in.key_held(eng::Key::Up) || in.key_held(eng::Key::Down) ||
				   in.key_held(eng::Key::Return);
		if (human) auto_mode = false;

		// Pala derecha (jugador); en auto-demo sigue la bola y dispara.
		{
			const eng::s16 old = right_y;
			if (auto_mode) {
				const eng::s16 target = static_cast<eng::s16>((ball_y_q >> 8) + kBall / 2);
				const eng::s16 center = static_cast<eng::s16>(right_y + kPaddleH / 2);
				if (center + 2 < target) right_y = static_cast<eng::s16>(right_y + 3);
				else if (center > target + 2) right_y = static_cast<eng::s16>(right_y - 3);
			} else if (right_stun == 0u) {
				if (in.pad0.up || in.pad1.up || in.key_held(eng::Key::Up)) right_y = static_cast<eng::s16>(right_y - 3);
				if (in.pad0.down || in.pad1.down || in.key_held(eng::Key::Down)) right_y = static_cast<eng::s16>(right_y + 3);
				right_y = static_cast<eng::s16>(right_y + eng::util::clamp<eng::s16>(in.mouse.dy, -8, 8));
			}
			right_y = eng::util::clamp<eng::s16>(right_y, kPaddleMin, kPaddleMax);
			right_vy = static_cast<eng::s16>(auto_mode ? 0 : (right_y - old));
		}

		// Pala izquierda (IA); se congela mientras esta aturdida.
		{
			const eng::s16 old = left_y;
			if (left_stun == 0u) {
				const eng::s16 target = static_cast<eng::s16>((ball_y_q >> 8) + kBall / 2);
				const eng::s16 center = static_cast<eng::s16>(left_y + kPaddleH / 2);
				const eng::s16 speed = ball_vx_q < 0 ? 2 : 1;
				if (center + 2 < target) left_y = static_cast<eng::s16>(left_y + speed);
				else if (center > target + 2) left_y = static_cast<eng::s16>(left_y - speed);
			}
			left_y = eng::util::clamp<eng::s16>(left_y, kPaddleMin, kPaddleMax);
			left_vy = static_cast<eng::s16>(left_y - old);
		}

		// Disparos: jugador (input o auto) y IA.
		auto has_shot = [&](eng::u8 owner) {
			for (eng::u16 i = 0u; i < shots.capacity(); ++i) {
				if (shots.active(i) && shots.at(i).owner == owner) return true;
			}
			return false;
		};
		const bool fire = !auto_mode && (in.pad0.fire || in.pad1.fire ||
				  in.key_held(eng::Key::Return) || in.mouse.left_button);
		if (fire && fire_cd >= (auto_mode ? 180u : 12u) && right_stun == 0u && !has_shot(1u)) {
			fire_cd = 0u;
			(void)shots.spawn(static_cast<eng::s16>(kRightX - kBall),
					  static_cast<eng::s16>(right_y + 14), -4, 0, 84u, 1u, 0u);
		}
		if (!auto_mode && ai_fire_cd >= 220u && left_stun == 0u && !has_shot(0u)) {
			ai_fire_cd = 0u;
			(void)shots.spawn(static_cast<eng::s16>(kLeftX + kPaddleW),
					  static_cast<eng::s16>(left_y + 14), 3, 0, 110u, 0u, 0u);
		}

		(void)shots.step();
		ball_anim.update();
		bolt_anim.update();

		// Avance de la bola en Q8 y resolucion de muros con Collision::resolve.
		ball_x_q += ball_vx_q;
		ball_y_q += ball_vy_q;
		eng::s16 bx = static_cast<eng::s16>((ball_x_q + 128) >> 8);
		eng::s16 by = static_cast<eng::s16>((ball_y_q + 128) >> 8);

		const eng::Box top_wall {0, static_cast<eng::s16>(kTop - 8), static_cast<eng::u16>(kWidth), 8u};
		const eng::Box bottom_wall {0, kBottom, static_cast<eng::u16>(kWidth), 4u};
		auto hit_wall = [&](const eng::Box& wall, bool bottom) {
			const auto r = eng::Collision::resolve(ball_box(bx, by), wall, eng::Collision::Axis::Y);
			if (r.hit() && ((bottom && ball_vy_q > 0) || (!bottom && ball_vy_q < 0))) {
				ball_y_q += static_cast<eng::s32>(r.dy) << 8;
				by = static_cast<eng::s16>(by + r.dy);
				ball_vy_q = static_cast<eng::s16>(-ball_vy_q);
			}
		};
		hit_wall(top_wall, false);
		hit_wall(bottom_wall, true);

		// Palas: separacion y rebote con angulo + velocidad de la pala.
		const eng::Box left_p = paddle_box(kLeftX, left_y);
		if (ball_vx_q < 0 && eng::Collision::overlaps(ball_box(bx, by), left_p)) {
			const auto r = eng::Collision::resolve(ball_box(bx, by), left_p, eng::Collision::Axis::X);
			if (r.hit()) {
				ball_x_q += static_cast<eng::s32>(r.dx) << 8;
				bx = static_cast<eng::s16>(bx + r.dx);
				bounce_paddle(false, left_p, left_vy, by);
				if (ball_vy_q > -160 && ball_vy_q < 160) {
					ball_vy_q = serve_left ? 224 : -224;
					serve_left = !serve_left;
				}
			}
		}
		const eng::Box right_p = paddle_box(kRightX, right_y);
		if (ball_vx_q > 0 && eng::Collision::overlaps(ball_box(bx, by), right_p)) {
			const auto r = eng::Collision::resolve(ball_box(bx, by), right_p, eng::Collision::Axis::X);
			if (r.hit()) {
				ball_x_q += static_cast<eng::s32>(r.dx) << 8;
				bx = static_cast<eng::s16>(bx + r.dx);
				bounce_paddle(true, right_p, right_vy, by);
				if (ball_vy_q > -160 && ball_vy_q < 160) {
					ball_vy_q = serve_left ? 224 : -224;
					serve_left = !serve_left;
				}
			}
		}

		// Colisiones de proyectiles: bola y palas.
		const eng::Box ball_now = ball_box(bx, by);
		for (eng::u16 i = 0u; i < shots.capacity(); ++i) {
			if (!shots.active(i)) continue;
			const eng::Projectile& p = shots.at(i);
			const eng::Box sb {p.x, p.y, 8u, 4u};
			if (eng::Collision::overlaps(sb, ball_now)) {
				(void)shots.release(i);
				ball_vx_q = static_cast<eng::s16>(-ball_vx_q);
				ball_vy_q = eng::util::clamp<eng::s16>(
					static_cast<eng::s16>(ball_vy_q + (p.owner == 1u ? -96 : 96)), -600, 600);
				continue;
			}
			if (p.owner == 1u) {
				if (eng::Collision::overlaps(sb, left_p)) {
					(void)shots.release(i);
					left_stun = 38u;
				}
			} else if (eng::Collision::overlaps(sb, right_p)) {
				(void)shots.release(i);
				if (!auto_mode) right_stun = 28u;
			}
		}

		// Fin de rally: el jugador pierde vida si la bola sale por la derecha.
		if (bx + kBall > kWidth) {
			if (state != nullptr) {
				if (state->lives > 0u) --state->lives;
				if (state->lives == 0u) {
					if (over != nullptr) (void)app.set_scene(*over);
					return;
				}
			}
			reset_ball(-1);
		} else if (bx < 0) {
			reset_ball(1);
		} else if (by < kTop) {
			ball_y_q = static_cast<eng::s32>(kTop) << 8;
			ball_vy_q = static_cast<eng::s16>(ball_vy_q < 0 ? -ball_vy_q : ball_vy_q);
		}
	}

	void restore_core(auto& s, const GameState& gs, eng::s16 x, eng::s16 y, eng::u16 w, eng::u16 h) {
		if (!gs.bg.valid() || x < 0 || y < 0) return;
		const eng::s16 x0 = static_cast<eng::s16>(x & ~15);
		eng::s16 x1 = static_cast<eng::s16>((x + static_cast<eng::s16>(w) - 1) & ~15);
		eng::u16 rw = static_cast<eng::u16>(x1 - x0 + 16);
		if (static_cast<eng::s16>(x0 + rw) > kWidth) {
			rw = static_cast<eng::u16>(kWidth - x0);
			if (rw == 0u || (rw & 15u) != 0u) return;
		}
		(void)s.bitmap(gs.bg, eng::Box {x0, y, rw, h}, static_cast<eng::u16>(x0), 0u,
			       static_cast<eng::u16>(y));
	}

	void render(auto& app) {
		auto s = app.screen();
		const GameState* gs = state;
		if (gs == nullptr) return;
		const bool was_drawn = drawn;

		const eng::s16 bx = static_cast<eng::s16>((ball_x_q + 128) >> 8);
		const eng::s16 by = static_cast<eng::s16>((ball_y_q + 128) >> 8);
		const eng::u8 lives = gs->lives;
		const eng::u8 left_frame = (left_stun > 0u && ((left_stun >> 2) & 1u) != 0u) ? 1u : 0u;
		const eng::u8 right_frame = (right_stun > 0u && ((right_stun >> 2) & 1u) != 0u) ? 1u : 0u;

		if (!was_drawn) {
			if (gs->bg.valid()) {
				(void)s.bitmap(gs->bg, eng::Box {0, 0, static_cast<eng::u16>(kWidth),
								static_cast<eng::u16>(kHeight)});
			} else {
				(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
							    static_cast<eng::u16>(kHeight)});
			}
			drawn = true;
		} else {
			// Restaura del fondo estatico solo las cajas previas (sin copiar la pantalla).
			if (pips_drawn && prev_lives != lives) {
				(void)s.bitmap(gs->bg, eng::Box {224, 8, 64u, 8u}, 224u, 0u, 8u);
			}
			restore_core(s, *gs, prev_ball_x, prev_ball_y, 8u, 8u);
			auto restore_paddle = [&](eng::s16 x, eng::s16 old_y, eng::s16 new_y) {
				if (old_y == new_y) return;
				if (new_y > old_y) {
					(void)s.bitmap(gs->bg, eng::Box {x, old_y, static_cast<eng::u16>(kPaddleW),
								 static_cast<eng::u16>(new_y - old_y)},
						       static_cast<eng::u16>(x), 0u, static_cast<eng::u16>(old_y));
				} else {
					const eng::s16 y = static_cast<eng::s16>(new_y + kPaddleH);
					(void)s.bitmap(gs->bg, eng::Box {x, y, static_cast<eng::u16>(kPaddleW),
								 static_cast<eng::u16>(old_y - new_y)},
						       static_cast<eng::u16>(x), 0u, static_cast<eng::u16>(y));
				}
			};
			restore_paddle(kLeftX, prev_left_y, left_y);
			restore_paddle(kRightX, prev_right_y, right_y);
			for (eng::u8 i = 0u; i < 32u; ++i) {
				if ((prev_bolt_mask & (1u << i)) == 0u) continue;
				restore_core(s, *gs, prev_bolt_x[i], prev_bolt_y[i], 8u, 4u);
			}
		}

		// Vidas: un unico sprite de 4 frames (3..0 pips).
		if (!pips_drawn || prev_lives != lives) {
			(void)s.sprite(gs->lives_sprite, 232, 8, static_cast<eng::u8>(kLives - lives));
			pips_drawn = true;
			prev_lives = lives;
		}

		// Palas y bola animada (solo se redibuja lo que cambio).
		if (left_y != prev_left_y || left_frame != prev_left_frame)
			(void)s.sprite(gs->paddle_cyan, kLeftX, left_y, left_frame);
		if (right_y != prev_right_y || right_frame != prev_right_frame)
			(void)s.sprite(gs->paddle_orange, kRightX, right_y, right_frame);
		(void)s.sprite(gs->ball, static_cast<eng::s16>(bx - 4), by,
			       ball_anim.frame());

		// Bolt de disparos mediante SpriteLayer.
		bolts.clear();
		eng::u32 mask = 0u;
		for (eng::u16 i = 0u; i < shots.capacity(); ++i) {
			if (!shots.active(i)) continue;
			const eng::Projectile& p = shots.at(i);
			eng::Actor a {};
			a.sprite = gs->bolt;
			a.x = static_cast<eng::s16>(p.x - 4);
			a.y = p.y;
			a.frame = bolt_anim.frame();
			a.visible = true;
			(void)bolts.add(a);
			if (i < 32u) {
				mask |= (1u << i);
				prev_bolt_x[i] = p.x;
				prev_bolt_y[i] = p.y;
			}
		}
		prev_bolt_mask = mask;
		(void)s.bobs(bolts);

		prev_left_y = left_y;
		prev_right_y = right_y;
		prev_left_frame = left_frame;
		prev_right_frame = right_frame;
		prev_ball_x = bx;
		prev_ball_y = by;

		if (was_drawn && !text_drawn) {
			(void)s.text_words(16, 8, "PONG 701", 1u);
			text_drawn = true;
		}
		app.present();
	}
};

struct TitleScene : eng::Scene {
	PlayScene* play = nullptr;
	GameState* state = nullptr;
	eng::u32 tick = 0u;
	eng::u8 phase = 0u;

	void enter(auto&) {
		tick = 0u;
		phase = 0u;
	}
	void update(auto& app) {
		++tick;
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		if ((tick > 20u && in.any_pressed()) || tick >= 120u) {
			if (play != nullptr) (void)app.set_scene(*play);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		if (phase == 0u) {
			if (state != nullptr && state->bg.valid()) {
				(void)s.bitmap(state->bg, eng::Box {0, 0, static_cast<eng::u16>(kWidth),
								 static_cast<eng::u16>(kHeight)});
			} else {
				(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
							    static_cast<eng::u16>(kHeight)});
			}
			(void)s.fill_box(eng::Box {64, 96, 192, 40}, 2u);
			phase = 1u;
		} else if (phase == 1u) {
			(void)s.text_words(128, 64, "PONG 701", 1u);
			(void)s.text_words(128, 168, "PRESS FIRE", 1u);
			phase = 2u;
		}
		app.present();
	}
};

struct OverScene : eng::Scene {
	TitleScene* title = nullptr;
	GameState* state = nullptr;
	eng::u32 tick = 0u;
	eng::u8 phase = 0u;

	void enter(auto&) {
		tick = 0u;
		phase = 0u;
	}
	void update(auto& app) {
		++tick;
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		if ((tick > 30u && in.any_pressed()) || tick >= 180u) {
			if (title != nullptr) (void)app.set_scene(*title);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		if (phase == 0u) {
			if (state != nullptr && state->bg.valid()) {
				(void)s.bitmap(state->bg, eng::Box {0, 0, static_cast<eng::u16>(kWidth),
								 static_cast<eng::u16>(kHeight)});
			} else {
				(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
							    static_cast<eng::u16>(kHeight)});
			}
			(void)s.fill_box(eng::Box {64, 96, 192, 40}, 5u);
			phase = 1u;
		} else if (phase == 1u) {
			(void)s.text_words(128, 64, "GAME OVER", 1u);
			(void)s.text_words(128, 168, "PRESS FIRE", 1u);
			phase = 2u;
		}
		app.present();
	}
};

struct PongGame {
	GameState state {};
	PlayScene play {};
	OverScene over {};
	TitleScene title {};

	void init(auto& app) {
		state.bg = app.assets().bitmap("bg");
		state.ball = app.assets().sprite("ball");
		state.paddle_cyan = app.assets().sprite("paddle_cyan");
		state.paddle_orange = app.assets().sprite("paddle_orange");
		state.bolt = app.assets().sprite("bolt");
		state.lives_sprite = app.assets().sprite("lives");
		play.over = &over;
		play.state = &state;
		over.title = &title;
		over.state = &state;
		title.play = &play;
		title.state = &state;
		(void)app.push_scene(title);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = 320u;
	display.height = 256u;
	display.color_depth = 4u;
	display.palette.color[0] = 0x003u; // fondo azul muy oscuro
	display.palette.color[1] = 0xfffu; // blanco
	display.palette.color[2] = 0x0ffu; // cian
	display.palette.color[3] = 0xf80u; // naranja
	display.palette.color[4] = 0x555u; // gris
	display.palette.color[5] = 0xf00u; // rojo
	display.palette.color[6] = 0xff0u; // amarillo
	display.palette.color[7] = 0x115u; // azul profundo
	display.palette.color[8] = 0x46au; // azul medio
	display.palette.color[9] = 0x8cfu; // azul claro
	display.palette.color[10] = 0x864u; // estrella cálida
	display.palette.color[11] = 0x639u; // violeta
	display.palette.color[12] = 0x0aau; // turquesa
	display.palette.color[13] = 0x840u; // marrón
	display.palette.color[14] = 0x5c4u; // verde
	display.palette.color[15] = 0xf6au; // rosa
	display.name = "PONG";
	display.number = 701u;
	display.version_major = 1u;
	display.version_minor = 1u;
	PongGame game {};
	return eng::run_game(game, display);
}
