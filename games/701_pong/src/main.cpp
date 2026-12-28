// 701 PONG - segundo juego real D-only (ademas de 700_arkanoid).
//
// Unico include del engine: <eng/api/game_api.hpp>. Usa escenas, Screen, input, Collision,
// texto por palabras y salida ordenada (Escape -> request_stop) sin nombrar backend,
// registros, Copper ni Blitter.

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::s16 kWidth = 320;
constexpr eng::s16 kHeight = 256;
constexpr eng::s16 kBall = 8;
constexpr eng::s16 kPaddleW = 8;
constexpr eng::s16 kPaddleH = 32;
constexpr eng::s16 kLeftX = 24;
constexpr eng::s16 kRightX = 288;
constexpr eng::s16 kTop = 32;
constexpr eng::s16 kPaddleMin = 32;
constexpr eng::s16 kPaddleMax = 224;
constexpr eng::u8 kLives = 3u;

struct GameState {
	eng::u8 lives = kLives;
};

struct OverScene;

struct PlayScene : eng::Scene {
	OverScene* over = nullptr;
	GameState* state = nullptr;
	eng::s16 left_y = 112;
	eng::s16 right_y = 112;
	eng::s16 bx = 156;
	eng::s16 by = 120;
	eng::s16 vx = 2;
	eng::s16 vy = 1;
	eng::s16 prev_left_y = 112;
	eng::s16 prev_right_y = 112;
	eng::s16 prev_bx = 156;
	eng::s16 prev_by = 120;
	eng::u8 prev_lives = kLives;
	bool drawn = false;
	bool text_drawn = false;

	void enter(auto& app) {
		(void)app;
		if (state != nullptr && state->lives == 0u) state->lives = kLives;
		left_y = right_y = 112;
		bx = 156;
		by = 120;
		vx = 2;
		vy = 1;
		prev_left_y = left_y;
		prev_right_y = right_y;
		prev_bx = bx;
		prev_by = by;
		prev_lives = state != nullptr ? state->lives : kLives;
		drawn = false;
		text_drawn = false;
	}

	static eng::Box ball_box(eng::s16 x, eng::s16 y) noexcept {
		return eng::Box {x, y, static_cast<eng::u16>(kBall), static_cast<eng::u16>(kBall)};
	}
	static eng::Box paddle_box(eng::s16 x, eng::s16 y) noexcept {
		return eng::Box {x, y, static_cast<eng::u16>(kPaddleW), static_cast<eng::u16>(kPaddleH)};
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		if (in.pad0.up || in.key_held(static_cast<eng::u8>(eng::Key::Up))) right_y = static_cast<eng::s16>(right_y - 3);
		if (in.pad0.down || in.key_held(static_cast<eng::u8>(eng::Key::Down))) right_y = static_cast<eng::s16>(right_y + 3);
		right_y = static_cast<eng::s16>(right_y + in.mouse.dy);
		if (right_y < kPaddleMin) right_y = kPaddleMin;
		if (right_y > kPaddleMax) right_y = kPaddleMax;

		// IA de la pala izquierda: sigue el centro de la bola a 2 px/frame.
		const eng::s16 target = static_cast<eng::s16>(by - kPaddleH / 2 + kBall / 2);
		if (left_y + 16 < target) left_y = static_cast<eng::s16>(left_y + 2);
		else if (left_y + 16 > target) left_y = static_cast<eng::s16>(left_y - 2);
		if (left_y < kPaddleMin) left_y = kPaddleMin;
		if (left_y > kPaddleMax) left_y = kPaddleMax;

		bx = static_cast<eng::s16>(bx + vx);
		by = static_cast<eng::s16>(by + vy);
		const eng::Box bb = ball_box(bx, by);

		// Muros superior/inferior con Collision::resolve.
		const eng::Box top_wall {0, 24, static_cast<eng::u16>(kWidth), 8u};
		const eng::Box bottom_wall {0, 252, static_cast<eng::u16>(kWidth), 4u};
		auto hit_top = eng::Collision::resolve(bb, top_wall, eng::Collision::Axis::Y);
		if (hit_top.hit() && hit_top.dy > 0) {
			by = static_cast<eng::s16>(by + hit_top.dy);
			vy = static_cast<eng::s16>(-vy);
		}
		auto hit_bottom = eng::Collision::resolve(ball_box(bx, by), bottom_wall, eng::Collision::Axis::Y);
		if (hit_bottom.hit() && hit_bottom.dy < 0) {
			by = static_cast<eng::s16>(by + hit_bottom.dy);
			vy = static_cast<eng::s16>(-vy);
		}

		// Palas: separación por X y rebote con ángulo según el punto de impacto.
		const eng::Box left_p = paddle_box(kLeftX, left_y);
		if (vx < 0 && eng::Collision::overlaps(ball_box(bx, by), left_p)) {
			const auto r = eng::Collision::resolve(ball_box(bx, by), left_p, eng::Collision::Axis::X);
			if (r.hit()) {
				bx = static_cast<eng::s16>(bx + r.dx);
				vx = static_cast<eng::s16>(-vx);
				const eng::s16 off = static_cast<eng::s16>((by + kBall / 2) - (left_y + kPaddleH / 2));
				vy = static_cast<eng::s16>(eng::util::clamp<eng::s16>(static_cast<eng::s16>(off / 6), -2, 2));
			}
		}
		const eng::Box right_p = paddle_box(kRightX, right_y);
		if (vx > 0 && eng::Collision::overlaps(ball_box(bx, by), right_p)) {
			const auto r = eng::Collision::resolve(ball_box(bx, by), right_p, eng::Collision::Axis::X);
			if (r.hit()) {
				bx = static_cast<eng::s16>(bx + r.dx);
				vx = static_cast<eng::s16>(-vx);
				const eng::s16 off = static_cast<eng::s16>((by + kBall / 2) - (right_y + kPaddleH / 2));
				vy = static_cast<eng::s16>(eng::util::clamp<eng::s16>(static_cast<eng::s16>(off / 6), -2, 2));
			}
		}

		if (bx > kWidth) {
			if (state != nullptr) {
				if (state->lives > 0u) --state->lives;
				if (state->lives == 0u) {
					if (over != nullptr) (void)app.set_scene(*over);
					return;
				}
			}
			bx = 156;
			by = 120;
			vx = 2;
			vy = 1;
		} else if (bx + kBall < 0) {
			bx = 156;
			by = 120;
			vx = -2;
			vy = 1;
		}
		if (by < kTop) {
			by = kTop;
			vy = static_cast<eng::s16>(vy < 0 ? -vy : vy);
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		const eng::s16 lives = state != nullptr ? state->lives : 0u;
		if (!drawn) {
			(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
						    static_cast<eng::u16>(kHeight)});
			// Palas, bola y pips iniciales.
			(void)s.fill_box(paddle_box(kLeftX, left_y), 2u);
			(void)s.fill_box(paddle_box(kRightX, right_y), 3u);
			(void)s.fill_box(ball_box(bx, by), 1u);
			for (eng::u8 i = 0u; i < lives; ++i) {
				(void)s.fill_box(eng::Box {static_cast<eng::s16>(240 + i * 16), 8, 8, 8}, 3u);
			}
			prev_left_y = left_y;
			prev_right_y = right_y;
			prev_bx = bx;
			prev_by = by;
			prev_lives = lives;
			drawn = true;
		} else {
			if (prev_bx != bx || prev_by != by) {
				(void)s.clear_box(ball_box(prev_bx, prev_by));
				(void)s.fill_box(ball_box(bx, by), 1u);
				prev_bx = bx;
				prev_by = by;
			}
			if (prev_left_y != left_y) {
				(void)s.clear_box(paddle_box(kLeftX, prev_left_y));
				(void)s.fill_box(paddle_box(kLeftX, left_y), 2u);
				prev_left_y = left_y;
			}
			if (prev_right_y != right_y) {
				(void)s.clear_box(paddle_box(kRightX, prev_right_y));
				(void)s.fill_box(paddle_box(kRightX, right_y), 3u);
				prev_right_y = right_y;
			}
			if (prev_lives != lives) {
				(void)s.clear_box(eng::Box {232, 8, 64, 8});
				for (eng::u8 i = 0u; i < lives; ++i) {
					(void)s.fill_box(eng::Box {static_cast<eng::s16>(240 + i * 16), 8, 8, 8}, 3u);
				}
				prev_lives = lives;
			}
			if (!text_drawn) {
				(void)s.text_words(16, 8, "PONG", 1u);
				text_drawn = true;
			}
		}
		app.present();
	}
};

struct TitleScene : eng::Scene {
	PlayScene* play = nullptr;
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
		if ((tick > 30u && in.any_pressed()) || tick >= 300u) {
			if (play != nullptr) (void)app.set_scene(*play);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		if (phase == 0u) {
			(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
						    static_cast<eng::u16>(kHeight)});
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
		if ((tick > 40u && in.any_pressed()) || tick >= 400u) {
			if (title != nullptr) (void)app.set_scene(*title);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		if (phase == 0u) {
			(void)s.clear_box(eng::Box {0, 0, static_cast<eng::u16>(kWidth),
						    static_cast<eng::u16>(kHeight)});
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
		play.over = &over;
		play.state = &state;
		over.title = &title;
		title.play = &play;
		(void)app.push_scene(title);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = 320u;
	display.height = 256u;
	display.color_depth = 4u;
	display.palette.color[0] = 0x003u;
	display.palette.color[1] = 0xfffu;
	display.palette.color[2] = 0x0ffu;
	display.palette.color[3] = 0xf80u;
	display.palette.color[4] = 0x555u;
	display.palette.color[5] = 0xf00u;
	display.name = "PONG";
	display.number = 701u;
	display.version_major = 1u;
	display.version_minor = 0u;
	PongGame game {};
	return eng::run_game(game, display);
}
