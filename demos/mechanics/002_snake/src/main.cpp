// Mecánica de rejilla: serpiente por celdas, crecimiento al comer y muerte por choque.
// Solo fachada (`App`, `Screen`, pad); sin heap, sin registros.

#include <eng/api/api.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u16 kHudY = 240u;
constexpr eng::s16 kCell = 16;
constexpr eng::s16 kCols = 20;
constexpr eng::s16 kRows = 15;
constexpr eng::u16 kMaxBody = kCols * kRows;

constexpr eng::u8 kBg = 0u;
constexpr eng::u8 kWhite = 1u;
constexpr eng::u8 kRed = 2u;
constexpr eng::u8 kYellow = 3u;
constexpr eng::u8 kGreen = 4u;
constexpr eng::u8 kCyan = 5u;
constexpr eng::u8 kOrange = 6u;

enum Dir : eng::u8 { Up = 0u, Right = 1u, Down = 2u, Left = 3u };

struct SnakeGame {
	eng::u8 m_body_x[kMaxBody] {};
	eng::u8 m_body_y[kMaxBody] {};
	eng::u16 m_len = 4u;
	eng::u16 m_head = 3u;
	eng::u16 m_tail = 0u;
	eng::u8 m_dir = Right;
	eng::u8 m_next = Right;
	eng::u8 m_food_x = 14u;
	eng::u8 m_food_y = 7u;
	eng::u32 m_rng = 0x1234567u;
	eng::u16 m_tick = 0u;
	eng::u16 m_dead_timer = 0u;
	eng::u32 m_score = 0u;
	bool m_dead = false;
	bool m_dead_bar = false;
	bool m_prev_fire = false;
	bool m_full = true;
	bool m_clearing = false;

	bool m_ev = false;
	bool m_ev_ate = false;
	eng::u8 m_ev_tail_x = 0u;
	eng::u8 m_ev_tail_y = 0u;
	eng::u8 m_ev_old_head_x = 0u;
	eng::u8 m_ev_old_head_y = 0u;
	eng::u8 m_ev_new_head_x = 0u;
	eng::u8 m_ev_new_head_y = 0u;

	eng::u16 idx(eng::u16 i) const { return static_cast<eng::u16>(i % kMaxBody); }
	eng::u8 cx(eng::u16 i) const { return m_body_x[idx(i)]; }
	eng::u8 cy(eng::u16 i) const { return m_body_y[idx(i)]; }

	eng::u16 interval() const {
		if (m_len < 10u) return 7u;
		if (m_len < 20u) return 6u;
		if (m_len < 32u) return 5u;
		return 4u;
	}

	bool occupied(eng::u8 x, eng::u8 y) const {
		for (eng::u16 i = 0u; i < m_len; ++i) {
			if (cx(static_cast<eng::u16>(m_tail + i)) == x &&
			    cy(static_cast<eng::u16>(m_tail + i)) == y) {
				return true;
			}
		}
		return false;
	}

	void place_food() {
		for (eng::u16 tries = 0u; tries < 600u; ++tries) {
			m_rng = m_rng * 1664525u + 1013904223u;
			const eng::u8 x = static_cast<eng::u8>((m_rng >> 16) % kCols);
			const eng::u8 y = static_cast<eng::u8>((m_rng >> 8) % kRows);
			if (!occupied(x, y)) {
				m_food_x = x;
				m_food_y = y;
				return;
			}
		}
		m_food_x = 0u;
		m_food_y = 0u;
	}

	void reset() {
		m_len = 4u;
		for (eng::u16 i = 0u; i < 4u; ++i) {
			m_body_x[i] = static_cast<eng::u8>(5u + i);
			m_body_y[i] = 7u;
		}
		m_head = 3u;
		m_tail = 0u;
		m_dir = Right;
		m_next = Right;
		m_tick = 0u;
		m_dead = false;
		m_dead_bar = false;
		m_dead_timer = 0u;
		m_score = 0u;
		m_ev = false;
		place_food();
		m_full = true;
	}

	void init(auto&) { reset(); }

	void read_input(const auto& in) {
		eng::u8 nd = m_dir;
		if (in.pad0.up) nd = Up;
		else if (in.pad0.down) nd = Down;
		else if (in.pad0.left) nd = Left;
		else if (in.pad0.right) nd = Right;
		if (nd != static_cast<eng::u8>((m_dir + 2u) & 3u)) m_next = nd;
	}

	void step() {
		const eng::u8 hx = cx(m_head);
		const eng::u8 hy = cy(m_head);
		m_dir = m_next;
		eng::s16 nx = static_cast<eng::s16>(hx);
		eng::s16 ny = static_cast<eng::s16>(hy);
		if (m_dir == Up) --ny;
		else if (m_dir == Down) ++ny;
		else if (m_dir == Left) --nx;
		else ++nx;
		if (nx < 0 || nx >= kCols || ny < 0 || ny >= kRows) {
			m_dead = true;
			m_dead_bar = true;
			m_dead_timer = 0u;
			return;
		}
		const eng::u8 ux = static_cast<eng::u8>(nx);
		const eng::u8 uy = static_cast<eng::u8>(ny);
		const bool ate = ux == m_food_x && uy == m_food_y;
		for (eng::u16 i = 0u; i < m_len; ++i) {
			if (i == 0u && !ate) continue;
			if (cx(static_cast<eng::u16>(m_tail + i)) == ux &&
			    cy(static_cast<eng::u16>(m_tail + i)) == uy) {
				m_dead = true;
				m_dead_bar = true;
				m_dead_timer = 0u;
				return;
			}
		}
		m_ev = true;
		m_ev_ate = ate;
		m_ev_old_head_x = hx;
		m_ev_old_head_y = hy;
		m_ev_new_head_x = ux;
		m_ev_new_head_y = uy;
		if (!ate) {
			m_ev_tail_x = cx(m_tail);
			m_ev_tail_y = cy(m_tail);
			m_tail = static_cast<eng::u16>((m_tail + 1u) % kMaxBody);
		} else {
			++m_len;
			++m_score;
			place_food();
		}
		m_head = static_cast<eng::u16>((m_head + 1u) % kMaxBody);
		m_body_x[m_head] = ux;
		m_body_y[m_head] = uy;
	}

	void update(auto& app) {
		const auto& in = app.input();
		const bool fire_edge = in.pad0.fire && !m_prev_fire;
		m_prev_fire = in.pad0.fire;
		if (m_full || m_clearing) return;
		if (m_dead) {
			++m_dead_timer;
			if (fire_edge || m_dead_timer >= 50u) reset();
			return;
		}
		if (fire_edge && (app.frame() & 1u) == 0u) reset();
		read_input(in);
		++m_tick;
		if (m_tick >= interval()) {
			m_tick = 0u;
			step();
		}
	}

	void draw_cell(eng::Screen& s, eng::u8 x, eng::u8 y, eng::u8 color) {
		(void)s.fill(eng::Box {static_cast<eng::s16>(x * kCell + 3),
				       static_cast<eng::s16>(y * kCell + 3), static_cast<eng::u16>(10),
				       static_cast<eng::u16>(10)},
			     color);
	}

	void draw_bar(eng::Screen& s) {
		eng::u16 w = static_cast<eng::u16>(m_len * 6u);
		if (w > 280u) w = 280u;
		(void)s.fill(eng::Box {28, static_cast<eng::s16>(kHudY + 5), w, 6},
			     (m_dead || m_dead_bar) ? kRed : kGreen);
	}

	void draw_food(eng::Screen& s) {
		(void)s.fill(eng::Box {static_cast<eng::s16>(m_food_x * kCell + 4),
				       static_cast<eng::s16>(m_food_y * kCell + 4), 8, 8},
			     kRed);
	}

	void render(auto& app) {
		auto s = app.screen();
		if (m_full) {
			m_full = false;
			m_clearing = true;
			m_ev = false;
			(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
			app.present();
			eng::amiga::mark_ready();
			return;
		}
		if (m_clearing) {
			m_clearing = false;
			for (eng::u16 i = 0u; i < m_len; ++i) {
				const bool head = i + 1u == m_len;
				draw_cell(s, cx(static_cast<eng::u16>(m_tail + i)),
					  cy(static_cast<eng::u16>(m_tail + i)), head ? kGreen : kCyan);
			}
			draw_food(s);
			draw_bar(s);
			app.present();
			eng::amiga::mark_ready();
			return;
		}
		if (m_ev) {
			m_ev = false;
			if (!m_ev_ate) {
				(void)s.fill(eng::Box {static_cast<eng::s16>(m_ev_tail_x * kCell + 3),
						       static_cast<eng::s16>(m_ev_tail_y * kCell + 3),
						       static_cast<eng::u16>(10), static_cast<eng::u16>(10)},
					     kBg);
			}
			draw_cell(s, m_ev_old_head_x, m_ev_old_head_y, kCyan);
			draw_cell(s, m_ev_new_head_x, m_ev_new_head_y, kGreen);
			if (m_ev_ate) {
				draw_food(s);
				draw_bar(s);
			}
		}
		if (m_dead_bar) {
			m_dead_bar = false;
			draw_bar(s);
		}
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
	display.palette.color[3] = 0xee2u;
	display.palette.color[4] = 0x2d2u;
	display.palette.color[5] = 0x6ffu;
	display.palette.color[6] = 0xf82u;
	display.palette.color[7] = 0xe4eu;
	SnakeGame game {};
	return eng::amiga::run_demo(game, display, eng::amiga::VblankWait::Active);
}
