// Mecánica de arcade clásica: paddle + pelota + ladrillos destructibles.
// Solo fachada (`App`, `Screen`, input); toda la física y colisiones viven aquí.

#include <eng/api/api.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u16 kHudY = 240u;
constexpr eng::u16 kPlayBottom = 240u;

constexpr eng::s16 kBallW = 6;
constexpr eng::s16 kBallH = 6;
constexpr eng::s16 kPaddleW = 48;
constexpr eng::s16 kPaddleH = 6;
constexpr eng::s16 kPaddleY = 224;

constexpr eng::s16 kBrickW = 24;
constexpr eng::s16 kBrickH = 10;
constexpr eng::s16 kBrickX0 = 22;
constexpr eng::s16 kBrickY0 = 24;
constexpr eng::s16 kBrickGapX = 4;
constexpr eng::s16 kBrickGapY = 4;
constexpr eng::s16 kBrickCols = 10;
constexpr eng::s16 kBrickRows = 5;
constexpr eng::u16 kBrickCount = 50u;

constexpr eng::u8 kColorBg = 0u;
constexpr eng::u8 kColorWhite = 1u;
constexpr eng::u8 kColorRed = 2u;
constexpr eng::u8 kColorGreen = 5u;
constexpr eng::u8 kColorCyan = 6u;
constexpr eng::u8 kColorMagenta = 7u;
constexpr eng::u8 kColorOrange = 3u;
constexpr eng::u8 kColorYellow = 4u;

constexpr eng::u8 kBrickColor[kBrickRows] = {kColorRed, kColorOrange, kColorYellow,
					      kColorGreen, kColorCyan};

enum class Phase : eng::u8 { Serve, Play, Win, Over };

eng::Box brick_box(eng::s16 col, eng::s16 row) {
	return eng::Box {static_cast<eng::s16>(kBrickX0 + col * (kBrickW + kBrickGapX)),
			 static_cast<eng::s16>(kBrickY0 + row * (kBrickH + kBrickGapY)), kBrickW,
			 kBrickH};
}

bool overlaps(eng::s16 ax, eng::s16 ay, eng::s16 aw, eng::s16 ah, const eng::Box& b) {
	return ax < b.x + b.w && ax + aw > b.x && ay < b.y + b.h && ay + ah > b.y;
}

struct BreakoutGame {
	bool m_brick[kBrickCount] {};
	bool m_brick_dirty[kBrickCount] {};
	eng::s16 m_paddle_x = 136;
	eng::s16 m_ball_x = 157;
	eng::s16 m_ball_y = 216;
	eng::s16 m_ball_vx = 0;
	eng::s16 m_ball_vy = 0;
	eng::u16 m_lives = 3u;
	eng::u16 m_timer = 0u;
	eng::u8 m_phase = static_cast<eng::u8>(Phase::Serve);
	bool m_full = true;
	bool m_repaint = false;
	bool m_repaint_clear = false;
	eng::u16 m_repaint_index = 0u;
	eng::s16 m_prev_paddle_x = 136;
	eng::s16 m_prev_ball_x = 157;
	eng::s16 m_prev_ball_y = 216;
	eng::u16 m_prev_lives = 0u;
	bool m_prev_fire = false;
	eng::u8 m_prev_phase = static_cast<eng::u8>(Phase::Serve);

	void init(auto&) { reset_all(); }

	void fill_bricks() {
		for (eng::u16 i = 0u; i < kBrickCount; ++i) {
			m_brick[i] = true;
			m_brick_dirty[i] = false;
		}
	}

	void place_ball_on_paddle() {
		m_ball_x = static_cast<eng::s16>(m_paddle_x + (kPaddleW - kBallW) / 2);
		m_ball_y = static_cast<eng::s16>(kPaddleY - kBallH);
		m_ball_vx = 0;
		m_ball_vy = 0;
	}

	void reset_all() {
		fill_bricks();
		m_paddle_x = 136;
		m_lives = 3u;
		m_timer = 0u;
		m_phase = static_cast<eng::u8>(Phase::Serve);
		place_ball_on_paddle();
		m_full = true;
	}

	void new_level() {
		fill_bricks();
		m_paddle_x = 136;
		m_timer = 0u;
		m_phase = static_cast<eng::u8>(Phase::Serve);
		place_ball_on_paddle();
		m_full = true;
	}

	void launch() {
		m_phase = static_cast<eng::u8>(Phase::Play);
		m_ball_vx = (m_paddle_x < 136) ? 2 : -2;
		m_ball_vy = -2;
		m_timer = 0u;
	}

	void serve_after_loss() {
		if (m_lives == 0u) {
			m_phase = static_cast<eng::u8>(Phase::Over);
			m_timer = 0u;
		} else {
			m_phase = static_cast<eng::u8>(Phase::Serve);
			m_timer = 0u;
			place_ball_on_paddle();
		}
	}

	void hit_brick() {
		eng::u16 alive = 0u;
		for (eng::u16 i = 0u; i < kBrickCount; ++i) {
			if (!m_brick[i]) continue;
			const eng::s16 col = static_cast<eng::s16>(i % kBrickCols);
			const eng::s16 row = static_cast<eng::s16>(i / kBrickCols);
			const eng::Box b = brick_box(col, row);
			if (!overlaps(m_ball_x, m_ball_y, kBallW, kBallH, b)) continue;
			m_brick[i] = false;
			m_brick_dirty[i] = true;
			m_ball_vy = static_cast<eng::s16>(-m_ball_vy);
			if (m_ball_y < b.y) m_ball_y = b.y;
			else m_ball_y = static_cast<eng::s16>(b.y + b.h);
			++alive;
			break;
		}
		(void)alive;
	}

	bool any_brick_left() const {
		for (eng::u16 i = 0u; i < kBrickCount; ++i) {
			if (m_brick[i]) return true;
		}
		return false;
	}

	void update(auto& app) {
		const auto& in = app.input();
		const bool fire_edge = in.pad0.fire && !m_prev_fire;
		m_prev_fire = in.pad0.fire;
		if ((app.frame() & 1u) != 0u || m_repaint) return;

		if (m_phase == static_cast<eng::u8>(Phase::Over)) {
			++m_timer;
			if (fire_edge || m_timer >= 90u) reset_all();
			return;
		}
		if (m_phase == static_cast<eng::u8>(Phase::Win)) {
			++m_timer;
			if (fire_edge || m_timer >= 60u) new_level();
			return;
		}

		if (in.pad0.left) m_paddle_x = static_cast<eng::s16>(m_paddle_x - 4);
		if (in.pad0.right) m_paddle_x = static_cast<eng::s16>(m_paddle_x + 4);
		if (m_paddle_x < 4) m_paddle_x = 4;
		if (m_paddle_x > static_cast<eng::s16>(kWidth - kPaddleW - 4)) {
			m_paddle_x = static_cast<eng::s16>(kWidth - kPaddleW - 4);
		}

		if (m_phase == static_cast<eng::u8>(Phase::Serve)) {
			place_ball_on_paddle();
			++m_timer;
			if (fire_edge || m_timer >= 25u) launch();
			return;
		}

		for (eng::u8 step = 0u; step < 2u; ++step) {
			m_ball_x = static_cast<eng::s16>(m_ball_x + m_ball_vx);
			m_ball_y = static_cast<eng::s16>(m_ball_y + m_ball_vy);
			if (m_ball_x < 4) {
				m_ball_x = 4;
				m_ball_vx = static_cast<eng::s16>(-m_ball_vx);
			}
			if (m_ball_x > static_cast<eng::s16>(kWidth - kBallW - 4)) {
				m_ball_x = static_cast<eng::s16>(kWidth - kBallW - 4);
				m_ball_vx = static_cast<eng::s16>(-m_ball_vx);
			}
			if (m_ball_y < 8) {
				m_ball_y = 8;
				m_ball_vy = static_cast<eng::s16>(-m_ball_vy);
			}
			if (m_ball_y < 110) hit_brick();
			const eng::Box paddle {m_paddle_x, kPaddleY, kPaddleW, kPaddleH};
			if (m_ball_vy > 0 && overlaps(m_ball_x, m_ball_y, kBallW, kBallH, paddle)) {
				m_ball_y = static_cast<eng::s16>(kPaddleY - kBallH);
				const eng::s16 rel = static_cast<eng::s16>(
					(m_ball_x + kBallW / 2) - (m_paddle_x + kPaddleW / 2));
				eng::s16 vx = static_cast<eng::s16>(rel / 8);
				if (vx > 3) vx = 3;
				if (vx < -3) vx = -3;
				if (vx == 0) vx = (rel < 0) ? -1 : 1;
				m_ball_vx = vx;
				m_ball_vy = -2;
			}
			if (m_ball_y + kBallH >= static_cast<eng::s16>(kPlayBottom)) {
				if (m_lives > 0u) --m_lives;
				serve_after_loss();
				return;
			}
			if (!any_brick_left()) {
				m_phase = static_cast<eng::u8>(Phase::Win);
				m_timer = 0u;
				return;
			}
		}
	}

	void draw_paddle(eng::Screen& s, eng::s16 x, eng::u8 color) {
		(void)s.fill(eng::Box {x, kPaddleY, kPaddleW, kPaddleH}, color);
	}

	void draw_ball(eng::Screen& s, eng::s16 x, eng::s16 y, eng::u8 color) {
		(void)s.fill(eng::Box {x, y, kBallW, kBallH}, color);
	}

	void draw_lives(eng::Screen& s) {
		(void)s.fill(eng::Box {0, static_cast<eng::s16>(kHudY), 44, 16}, kColorBg);
		(void)s.fill(eng::Box {264, static_cast<eng::s16>(kHudY), 48, 16}, kColorBg);
		for (eng::u16 i = 0u; i < m_lives; ++i) {
			(void)s.fill(
				eng::Box {static_cast<eng::s16>(8 + i * 12), static_cast<eng::s16>(kHudY + 4),
					  8, 8},
				kColorRed);
		}
		(void)s.fill(eng::Box {264, static_cast<eng::s16>(kHudY + 4), 48, 8},
				 m_phase == static_cast<eng::u8>(Phase::Win) ? kColorGreen
									     : kColorYellow);
	}

	void render(auto& app) {
		auto s = app.screen();
		eng::u8 paddle_color = kColorCyan;
		if (m_phase == static_cast<eng::u8>(Phase::Win)) paddle_color = kColorGreen;
		if (m_phase == static_cast<eng::u8>(Phase::Over)) paddle_color = kColorRed;

		if (m_full) {
			m_full = false;
			m_repaint = true;
			m_repaint_clear = true;
			m_repaint_index = 0u;
		}
		if (m_repaint) {
			if (m_repaint_clear) {
				m_repaint_clear = false;
				(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
			} else {
				eng::u16 painted = 0u;
				while (m_repaint_index < kBrickCount && painted < 6u) {
					const eng::u16 i = m_repaint_index++;
					if (m_brick[i]) {
						const eng::s16 col = static_cast<eng::s16>(i % kBrickCols);
						const eng::s16 row = static_cast<eng::s16>(i / kBrickCols);
						(void)s.fill(brick_box(col, row), kBrickColor[row]);
					}
					++painted;
				}
				if (m_repaint_index >= kBrickCount) {
					if (painted < 6u) {
						draw_lives(s);
						draw_paddle(s, m_paddle_x, paddle_color);
						draw_ball(s, m_ball_x, m_ball_y, kColorWhite);
						m_prev_ball_x = m_ball_x;
						m_prev_ball_y = m_ball_y;
						m_prev_paddle_x = m_paddle_x;
						m_prev_lives = m_lives;
						m_prev_phase = m_phase;
						m_repaint = false;
					}
				}
			}
			app.present();
			eng::amiga::mark_ready();
			return;
		}
		{
			for (eng::u16 i = 0u; i < kBrickCount; ++i) {
				if (!m_brick_dirty[i]) continue;
				m_brick_dirty[i] = false;
				const eng::s16 col = static_cast<eng::s16>(i % kBrickCols);
				const eng::s16 row = static_cast<eng::s16>(i / kBrickCols);
				(void)s.fill(brick_box(col, row), kColorBg);
			}
			if (m_prev_ball_x != m_ball_x || m_prev_ball_y != m_ball_y) {
				(void)s.fill(
					eng::Box {m_prev_ball_x, m_prev_ball_y, kBallW, kBallH}, kColorBg);
				draw_ball(s, m_ball_x, m_ball_y, kColorWhite);
			}
			if (m_prev_paddle_x != m_paddle_x ||
			    m_prev_phase != m_phase) {
				(void)s.fill(
					eng::Box {m_prev_paddle_x, kPaddleY, kPaddleW, kPaddleH}, kColorBg);
				draw_paddle(s, m_paddle_x, paddle_color);
			}
			if (m_prev_lives != m_lives || m_prev_phase != m_phase) draw_lives(s);
		}
		m_prev_ball_x = m_ball_x;
		m_prev_ball_y = m_ball_y;
		m_prev_paddle_x = m_paddle_x;
		m_prev_lives = m_lives;
		m_prev_phase = m_phase;
		(void)kColorBg;
		(void)kColorMagenta;
		app.present();
		eng::amiga::mark_ready();
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 3u;
	display.palette.color[0] = 0x000u;
	display.palette.color[1] = 0xfffu;
	display.palette.color[2] = 0xe22u;
	display.palette.color[3] = 0xf82u;
	display.palette.color[4] = 0xee2u;
	display.palette.color[5] = 0x2d2u;
	display.palette.color[6] = 0x6ffu;
	display.palette.color[7] = 0xe4eu;
	BreakoutGame game {};
	return eng::amiga::run_demo(game, display, eng::amiga::VblankWait::Polling);
}
