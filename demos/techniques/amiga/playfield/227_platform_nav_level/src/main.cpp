// Demo 227: nivel G1.1 con colision de tiles, one-way, plataforma movil y enemigo con A*.
// Lanzar:
//   bash ./tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release && bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --keep-running

#include <eng/api/api.hpp>
#include <eng/audio/sfx_mixer.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/graphics/sprite_manager.hpp>
#include <eng/graphics/sprite_writer.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/platform/amiga/input_poll.hpp>

namespace {

namespace scene = eng::scene;

constexpr eng::u16 kBytesPerRow = 40u;
constexpr eng::u8 kPlanes = 2u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kCols = 20u;
constexpr eng::u8 kRows = 16u;
constexpr eng::u16 kSpriteWords = 4096u;
constexpr eng::u16 kCookedWords = 8192u;
constexpr eng::u32 kReadyDetail = 0x00022700u;
constexpr eng::u32 kCoinSoundLen = 256u;
constexpr eng::u32 kBreakSoundLen = 512u;

const char* const kPlayerRows[16] = {
	"00000001", "00000012", "00000012", "00000123",
	"00000123", "00001234", "00001234", "00012345",
	"10000123", "21000123", "32100123", "43210123",
	"43210123", "32100123", "00000123", "00000012",
};
const char* const kEnemyRows[16] = {
	"00000000", "10000000", "21000000", "32100000",
	"43200000", "54300001", "65400012", "76500123",
	"76500234", "65400123", "54300012", "43200001",
	"32100000", "21000000", "10000000", "00000000",
};
const char* const kPlatformRows[16] = {
	"00000000", "11111111", "22222222", "23232323",
	"22222222", "11111111", "00000000", "00000000",
	"00000000", "00000000", "00000000", "00000000",
	"00000000", "00000000", "00000000", "00000000",
};

struct SolidFlags {
	const eng::map::TileFlagView* flags = nullptr;
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept {
		return flags != nullptr && flags->has(tx, ty, eng::map::TileFlag::Solid);
	}
};
struct OneWayFlags {
	const eng::map::TileFlagView* flags = nullptr;
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept {
		return flags != nullptr && flags->has(tx, ty, eng::map::TileFlag::OneWay);
	}
};
eng::u8 g_cells[kCols * kRows] {};
eng::u8 g_nav_cells[kCols * kRows] {};
eng::u16 g_flow_cost[512] {};
eng::u8 g_flow_dir[512] {};

constexpr eng::u8 kCoinCells[4][2] = {{6, 8}, {9, 5}, {13, 4}, {16, 8}};

struct EnemyAgent {
	eng::s16 x = 0;
	eng::s16 y = 0;
	eng::s16 sx = 0;
	eng::s16 sy = 0;
	eng::u16 wait = 0u;
};

struct PlatformNavDemo {
	static constexpr eng::SineTable<64, 64> m_sin {};
	using SolidQ = eng::playfield::TileBoxQuery<SolidFlags, 16u, 16u>;
	using OneWayQ = eng::playfield::OneWayTileQuery<OneWayFlags, 16u, 16u>;

	void init(auto& app) {
		auto backend = app.device();
		m_bitplane_block = backend.memory_manager().chip().template reserve<eng::PlaneTag>(
			kBytesPerRow * 256u * kPlanes, 16u);
		m_sprite_block = backend.memory_manager().chip().template reserve<eng::SpriteTag>(
			static_cast<eng::u32>(kSpriteWords) * 2u, 16u);
		m_cooked_block = backend.memory_manager().chip().template reserve<eng::SpriteTag>(
			static_cast<eng::u32>(kCookedWords) * 2u, 16u);
		m_copper_block = backend.memory_manager().chip().template reserve<eng::CopperTag>(8192u, 16u);
		m_coin_sound = backend.memory_manager().chip().template reserve<eng::AudioTag>(kCoinSoundLen, 4u);
		m_break_sound = backend.memory_manager().chip().template reserve<eng::AudioTag>(kBreakSoundLen, 4u);
		if (!m_bitplane_block.valid() || !m_sprite_block.valid() ||
		    !m_cooked_block.valid() || !m_copper_block.valid() || !m_coin_sound.valid() ||
		    !m_break_sound.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		generate_square(m_coin_sound.view.data(), kCoinSoundLen, 4u);
		generate_square(m_break_sound.view.data(), kBreakSoundLen, 16u);
		for (eng::u8 i = 0u; i < 2u; ++i) m_voice[i] = -1;
		build_level();
		build_bitmap();
		build_art();
		m_solid = SolidQ {.solid_tile = SolidFlags {&m_flags}, .world_w = 320, .world_h = 208};
		m_oneway = OneWayQ {.one_way = OneWayFlags {&m_flags}, .world_w = 320, .world_h = 208};
		if (!build_navigation()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_target = eng::graphics::make_bob_target(
			m_bitplane_block.mem_view_chip(), kBytesPerRow, 256u, kPlanes,
			eng::graphics::BobLayout::Planar);
		m_dir.set_cooked_pool(m_cooked_block.mem_view_chip());
		m_dir.set_budget(scene::SpriteBudget::from_blit_limits(m_frame_plan.blit_budget_limits()));
		m_ctx.targets = eng::Span<const eng::graphics::BobTarget> {&m_target, 1u};
		m_ctx.display_top = eng::copper::kPalVisibleFirstLine;
		if (!build_entities() || !build_frame(backend)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		if (!backend.takeover_copper(m_copper_view)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Display);
			return;
		}
		if (!m_sfx.init(backend.memory_manager())) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_sfx.set_master_volume(48u);
		m_sfx.reset_counter();
		m_hud_stats << "NAV A* + ONEWAY + MPLAT";
		eng::amiga::mark_ready(kReadyDetail);
	}

	void update(auto& app) {
		const eng::u16 t = static_cast<eng::u16>(app.frame());
		// Plataforma movil: rebota y arrastra al jugador si esta apoyado encima.
		const bool riding = m_platform.y == static_cast<eng::s16>(m_body.y + m_body.h) &&
				    m_body.x + m_body.w > m_platform.x &&
				    m_body.x < m_platform.x + m_platform.w;
		const auto pstep = m_platform.step();
		if (riding) m_body.x = static_cast<eng::s16>(m_body.x + pstep.dx);
		move_actor(m_platform_id, m_platform.x, m_platform.y);

		// Entrada: joystick manda durante 150 frames; si no, politica automatica.
		eng::amiga::poll_input(m_input);
		const auto& pad = m_input.pad0;
		const bool joy_left = pad.left && !pad.right;
		const bool joy_right = pad.right && !pad.left;
		const bool joy_up = pad.up && !pad.down;
		const bool joy_fire = pad.fire;
		if (joy_left || joy_right || joy_up || joy_fire) m_manual_frames = 150u;
		const bool manual = m_manual_frames != 0u;
		if (m_manual_frames != 0u) --m_manual_frames;
		const bool grounded = scene::has_contact(m_body.contacts, scene::contact_down);

		if (manual) {
			if (joy_left) m_run_dir = -1;
			if (joy_right) m_run_dir = 1;
			m_body.vx = joy_left ? -2 : (joy_right ? 2 : 0);
			if ((joy_fire || joy_up) && !m_prev_fire && grounded) m_body.vy = -10;
		} else {
			if (scene::has_contact(m_body.contacts, scene::contact_left) ||
			    scene::has_contact(m_body.contacts, scene::contact_right)) {
				m_run_dir = static_cast<eng::s8>(-m_run_dir);
				if (grounded) m_body.vy = -10;
				m_body.contacts &= static_cast<eng::u8>(~(scene::contact_left | scene::contact_right));
			}
			if (grounded && (t % 28u) == 0u) m_body.vy = -10;
			m_body.vx = static_cast<eng::s16>(m_run_dir * 2);
		}
		m_prev_fire = joy_fire || joy_up;
		m_body.vy = static_cast<eng::s16>(m_body.vy + 1);
		if (m_body.vy > 6) m_body.vy = 6;
		const auto solid_x = [&](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
			return m_solid(x, y, w, h) ||
			       scene::platform_solid_at(m_platform, x, y, w, h);
		};
		const auto solid_y = [&](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h,
					 eng::s16 old_y) {
			return m_solid(x, y, w, h) || m_oneway(x, y, w, h, old_y) ||
			       scene::platform_solid_at(m_platform, x, y, w, h);
		};
		(void)scene::move_kinematic_axes(m_body, solid_x, solid_y);
		break_head_tiles();
		collect_coins();
		const bool on_hazard = m_flags.has(static_cast<eng::s32>(m_body.x + m_body.w / 2) / 16,
						   static_cast<eng::s32>(m_body.y + m_body.h - 1) / 16,
						   eng::map::TileFlag::Hazard);
		move_actor(m_player_id, static_cast<eng::s16>(m_body.x - 2), m_body.y);

		// Dos enemigos siguen el mismo campo de flujo hacia la celda (17,11).
		for (eng::u8 i = 0u; i < 2u; ++i) {
			step_enemy(m_enemies[i]);
			move_actor(m_enemy_ids[i], m_enemies[i].x, m_enemies[i].y);
		}

		m_refreshed = m_dir.refresh_positions(m_ctx);
		auto backend = app.device();
		if (build_frame(backend)) {
			backend.commit_copper(m_copper_view);
			++m_frame_counter;
		}
		m_host_hud.tick(m_frame_counter, eng::debug::prof_clock());
		if ((t & 15u) == 0u) {
			m_hud_stats.clear();
			m_hud_stats << (manual ? "MAN " : "AUTO ") << "C" << m_coins << "/4 B"
				    << m_broken << " SFX" << active_voices() << "/2 N"
				    << m_sfx_played << " MX" << m_sfx.counter()
				    << (on_hazard ? " HAZ" : "");
			m_host_hud.draw(app.debug(), "227 PLATFORM NAV LEVEL",
					eng::debug::Version {1u, 0u}, m_frame_counter,
					eng::debug::prof_clock(), m_hud_stats.c_str());
		}
	}

	void render(auto& app) { (void)app; }

private:
	static constexpr eng::u8 hex_digit(char c) noexcept {
		return static_cast<eng::u8>(c >= 'A' ? (c - 'A' + 10) : (c - '0'));
	}

	void set_flag(eng::u8 tx, eng::u8 ty, eng::map::TileFlag f) noexcept {
		if (tx < kCols && ty < kRows) {
			g_cells[ty * kCols + tx] = static_cast<eng::u8>(
				g_cells[ty * kCols + tx] | static_cast<eng::u8>(f));
		}
	}

	void build_level() {
		for (eng::u16 i = 0u; i < kCols * kRows; ++i) g_cells[i] = 0u;
		for (eng::u8 y = 12u; y < kRows; ++y) {
			for (eng::u8 x = 0u; x < kCols; ++x) set_flag(x, y, eng::map::TileFlag::Solid);
		}
		for (eng::u8 y = 10u; y <= 11u; ++y) {
			set_flag(12, y, eng::map::TileFlag::Solid);
			set_flag(13, y, eng::map::TileFlag::Solid);
		}
		for (eng::u8 x = 4u; x <= 8u; ++x) set_flag(x, 10, eng::map::TileFlag::OneWay);
		for (eng::u8 x = 10u; x <= 14u; ++x) set_flag(x, 6, eng::map::TileFlag::OneWay);
		for (eng::u8 y = 9u; y <= 11u; ++y) set_flag(1, y, eng::map::TileFlag::Ladder);
		for (eng::u8 y = 6u; y <= 11u; ++y) set_flag(18, y, eng::map::TileFlag::Ladder);
		set_flag(16, 11, eng::map::TileFlag::Hazard);
		set_flag(10, 10, eng::map::TileFlag::Solid);
		set_flag(10, 10, eng::map::TileFlag::Breakable);
		set_flag(15, 10, eng::map::TileFlag::Solid);
		set_flag(15, 10, eng::map::TileFlag::Breakable);
		m_flags.bind(eng::Span<const eng::u8> {g_cells, kCols * kRows}, kCols, kRows);
	}

	static void generate_square(eng::u8* dst, eng::u32 len, eng::u32 half) {
		for (eng::u32 i = 0u; i < len; ++i) {
			dst[i] = ((i / half) & 1u) ? 24u : static_cast<eng::u8>(256u - 24u);
		}
	}

	eng::audio::SfxSample sound_sample(bool low) const {
		if (low) {
			return eng::audio::SfxSample {eng::Span<const eng::u8> {
				m_break_sound.view.as_const().data(), kBreakSoundLen}};
		}
		return eng::audio::SfxSample {eng::Span<const eng::u8> {
			m_coin_sound.view.as_const().data(), kCoinSoundLen}};
	}

	eng::u8 active_voices() const {
		eng::u8 n = 0u;
		for (eng::u8 i = 0u; i < 2u; ++i) {
			if (m_voice[i] >= 0 && m_sfx.is_playing(m_voice[i])) ++n;
		}
		return n;
	}

	/// Presupuesto de voces de juego: hasta 2 SFX simultaneos; si ambas estan ocupadas
	/// se roba por turnos la mas antigua (`m_voice_next`).
	void trigger_sfx(bool low) {
		if (!m_sfx.ready()) return;
		eng::u8 slot = 2u;
		for (eng::u8 i = 0u; i < 2u; ++i) {
			if (m_voice[i] < 0 || !m_sfx.is_playing(m_voice[i])) {
				slot = i;
				break;
			}
		}
		if (slot == 2u) {
			slot = m_voice_next;
			m_sfx.stop(m_voice[slot]);
		}
		m_voice_next = static_cast<eng::u8>((slot + 1u) & 1u);
		m_voice[slot] = m_sfx.play(sound_sample(low), low ? 2 : 3, eng::audio::LoopMode::Once);
		if (m_voice[slot] >= 0) ++m_sfx_played;
	}

	void clear_tile_bitmap(eng::u8 tx, eng::u8 ty) {
		constexpr eng::u16 kPlaneWords = kBytesPerRow * 256u / 2u;
		constexpr eng::u16 kRowWords = kBytesPerRow / 2u;
		auto words = m_bitplane_block.view.as_words();
		eng::u16* const base = words.data();
		for (eng::u16 y = static_cast<eng::u16>(ty * kTile);
		     y < static_cast<eng::u16>(ty * kTile + kTile); ++y) {
			for (eng::u8 pl = 0u; pl < kPlanes; ++pl) {
				base[pl * kPlaneWords + y * kRowWords + tx] = 0u;
			}
		}
	}

	void break_head_tiles() {
		if (!scene::has_contact(m_body.contacts, scene::contact_up) || m_body.y <= 0) return;
		const eng::s32 row = (static_cast<eng::s32>(m_body.y) - 1) / kTile;
		if (row < 0 || row >= kRows) return;
		const eng::s32 tx0 = static_cast<eng::s32>(m_body.x) / kTile;
		const eng::s32 tx1 = (static_cast<eng::s32>(m_body.x) + m_body.w - 1) / kTile;
		for (eng::s32 tx = tx0; tx <= tx1; ++tx) {
			if (!m_flags.has(tx, row, eng::map::TileFlag::Breakable)) continue;
			const eng::u8 idx = static_cast<eng::u8>(row * kCols + tx);
			const eng::u8 clear_mask = static_cast<eng::u8>(
				~(static_cast<eng::u8>(eng::map::TileFlag::Solid) |
				  static_cast<eng::u8>(eng::map::TileFlag::Breakable)));
			g_cells[idx] = static_cast<eng::u8>(g_cells[idx] & clear_mask);
			clear_tile_bitmap(static_cast<eng::u8>(tx), static_cast<eng::u8>(row));
			++m_broken;
			trigger_sfx(true);
		}
	}

	void collect_coins() {
		for (eng::u8 c = 0u; c < 4u; ++c) {
			if (m_coin_taken[c]) continue;
			const eng::s16 cx = static_cast<eng::s16>(kCoinCells[c][0] * kTile + 8);
			const eng::s16 cy = static_cast<eng::s16>(kCoinCells[c][1] * kTile + 8);
			const eng::s16 px = static_cast<eng::s16>(m_body.x + m_body.w / 2);
			const eng::s16 py = static_cast<eng::s16>(m_body.y + m_body.h / 2);
			const eng::s16 dx = px > cx ? static_cast<eng::s16>(px - cx) : static_cast<eng::s16>(cx - px);
			const eng::s16 dy = py > cy ? static_cast<eng::s16>(py - cy) : static_cast<eng::s16>(cy - py);
			if (dx <= 10 && dy <= 10) {
				m_coin_taken[c] = true;
				clear_tile_bitmap(kCoinCells[c][0], kCoinCells[c][1]);
				++m_coins;
				trigger_sfx(false);
			}
		}
	}

	void step_enemy(EnemyAgent& e) {
		if (e.wait != 0u) {
			--e.wait;
			if (e.wait == 0u) {
				e.x = e.sx;
				e.y = e.sy;
			}
			return;
		}
		eng::u16 cell = 0u;
		if (!m_nav.index_at_pixel(e.x, e.y, kTile, kTile, cell)) {
			e.wait = 20u;
			return;
		}
		eng::s16 tx = 0;
		eng::s16 ty = 0;
		if (!m_nav.flow_target(cell, eng::Span<const eng::u8> {g_flow_dir, 512u}, kTile,
				       kTile, tx, ty)) {
			e.wait = 40u;
			return;
		}
		if (e.x < tx) e.x = static_cast<eng::s16>(e.x + (tx - e.x > 2 ? 2 : (tx - e.x)));
		else if (e.x > tx) e.x = static_cast<eng::s16>(e.x - (e.x - tx > 2 ? 2 : (e.x - tx)));
		if (e.y < ty) e.y = static_cast<eng::s16>(e.y + (ty - e.y > 2 ? 2 : (ty - e.y)));
		else if (e.y > ty) e.y = static_cast<eng::s16>(e.y - (e.y - ty > 2 ? 2 : (e.y - ty)));
	}

	void build_bitmap() {
		auto words = m_bitplane_block.view.as_words();
		words.fill(0u);
		constexpr eng::u16 kPlaneWords = kBytesPerRow * 256u / 2u;
		constexpr eng::u16 kRowWords = kBytesPerRow / 2u;
		eng::u16* const base = words.data();
		for (eng::u16 y = 0u; y < 256u; ++y) {
			for (eng::u16 x = 0u; x < 320u; ++x) {
				const eng::u8 tx = static_cast<eng::u8>(x / kTile);
				const eng::u8 ty = static_cast<eng::u8>(y / kTile);
				const eng::u16 lx = static_cast<eng::u16>(x & 15u);
				const eng::u16 ly = static_cast<eng::u16>(y & 15u);
				const eng::u8 fl = m_flags.flags_at(tx, ty);
				const eng::u8 solid = static_cast<eng::u8>(eng::map::TileFlag::Solid);
				eng::u8 color = 0u;
				if (m_flags.has(tx, ty, eng::map::TileFlag::Breakable)) {
					color = ((ly & 7u) == 0u || lx == 0u || lx == 15u) ? 3u : 2u;
				} else if ((fl & solid) != 0u) {
					color = 1u;
					if (ty == 0u || (m_flags.flags_at(tx, ty - 1u) & solid) == 0u) color = 2u;
					else if ((ly & 7u) == 0u || ((x + ((y >> 3) & 1u) * 8u) & 15u) == 0u) color = 0u;
				} else if (m_flags.has(tx, ty, eng::map::TileFlag::OneWay)) {
					if (ly < 3u) color = 2u;
					else if (ly < 5u && (lx & 3u) == 0u) color = 2u;
				} else if (m_flags.has(tx, ty, eng::map::TileFlag::Ladder)) {
					if (lx == 5u || lx == 10u || ly == 3u || ly == 10u) color = 3u;
				} else if (m_flags.has(tx, ty, eng::map::TileFlag::Hazard)) {
					if (ly >= 9u && ((lx + (ly - 9u) * 3u) & 3u) < 2u) color = 3u;
				} else {
					const eng::u16 star = static_cast<eng::u16>((x * 37u + y * 91u) & 255u);
					if ((x & 7u) == 0u && (y & 3u) == 0u && star < 8u) color = (star & 1u) ? 1u : 2u;
				}
				for (eng::u8 c = 0u; c < 4u; ++c) {
					const eng::s16 dx = static_cast<eng::s16>(x) - static_cast<eng::s16>(kCoinCells[c][0] * kTile + 8);
					const eng::s16 dy = static_cast<eng::s16>(y) - static_cast<eng::s16>(kCoinCells[c][1] * kTile + 8);
					const eng::s16 adx = dx < 0 ? static_cast<eng::s16>(-dx) : dx;
					const eng::s16 ady = dy < 0 ? static_cast<eng::s16>(-dy) : dy;
					if (adx + ady <= 4) { color = 3u; break; }
				}
				const eng::u16 bit = static_cast<eng::u16>(0x8000u >> (x & 15u));
				for (eng::u8 pl = 0u; pl < kPlanes; ++pl) {
					if ((color & static_cast<eng::u8>(1u << pl)) != 0u) {
						base[pl * kPlaneWords + y * kRowWords + (x >> 4)] =
							static_cast<eng::u16>(base[pl * kPlaneWords + y * kRowWords + (x >> 4)] | bit);
					}
				}
			}
		}
	}

	template <eng::u8 Planes>
	static eng::graphics::Visual build_sprite(eng::u16* dst, const char* const* rows) {
		eng::graphics::HwSpriteWriter<Planes> writer(
			eng::Span<eng::u16> {dst, static_cast<eng::usize>(kTile) * Planes}, kTile);
		for (eng::u16 y = 0u; y < kTile; ++y) {
			for (eng::u16 x = 0u; x < kTile; ++x) {
				const eng::u16 src = (x < 8u) ? x : static_cast<eng::u16>(15u - x);
				writer.set_pixel(x, y, hex_digit(rows[y][src]));
			}
		}
		return writer.visual();
	}

	void build_art() {
		eng::u16* const words = m_sprite_block.view.as_words().data();
		m_visuals[0] = build_sprite<4u>(words, kPlayerRows);
		m_visuals[1] = build_sprite<4u>(words + 64u, kEnemyRows);
		m_visuals[2] = build_sprite<2u>(words + 128u, kPlatformRows);
		auto& assets = m_dir.assets();
		for (eng::u8 v = 0u; v < 3u; ++v) m_visual_ids[v] = assets.add_visual(m_visuals[v]);
	}

	bool build_navigation() {
		// La mascara de navegacion son solo los tiles solidos (no one-way/ladder/hazard).
		for (eng::u16 i = 0u; i < kCols * kRows; ++i) {
			g_nav_cells[i] = (g_cells[i] & static_cast<eng::u8>(eng::map::TileFlag::Solid)) != 0u ? 1u : 0u;
		}
		m_nav_collision.bind(eng::Span<const eng::u8> {g_nav_cells, kCols * kRows}, kCols, kRows);
		m_nav = decltype(m_nav) {};
		m_nav.tiles = m_nav_collision;
		if (!m_nav.build_flow(17, 11, eng::Span<eng::u16> {g_flow_cost, 512u},
				      eng::Span<eng::u8> {g_flow_dir, 512u})) {
			return false;
		}
		m_enemies[0].sx = static_cast<eng::s16>(2u * kTile);
		m_enemies[0].sy = static_cast<eng::s16>(11u * kTile);
		m_enemies[1].sx = static_cast<eng::s16>(5u * kTile);
		m_enemies[1].sy = static_cast<eng::s16>(11u * kTile);
		for (eng::u8 i = 0u; i < 2u; ++i) {
			m_enemies[i].x = m_enemies[i].sx;
			m_enemies[i].y = m_enemies[i].sy;
			m_enemies[i].wait = 0u;
		}
		return true;
	}

	bool build_entities() {
		scene::SpriteDesc d {};
		d.hint.policy = scene::SpritePolicy::Sprite;
		d.transparency = scene::TransparencyMode::Opaque;
		d.background = scene::BackgroundPolicy::None;
		d.layout = eng::graphics::BobLayout::Planar;
		d.x = static_cast<eng::s16>(m_body.x - 2); d.y = m_body.y;
		d.hint.channel = 0u;
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[0]);
		m_player_id = m_dir.add(d);
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[1]);
		for (eng::u8 i = 0u; i < 2u; ++i) {
			d.hint.channel = static_cast<eng::u8>(2u + i * 2u);
			d.x = m_enemies[i].x; d.y = m_enemies[i].y;
			m_enemy_ids[i] = m_dir.add(d);
		}
		d.hint.channel = 6u;
		d.x = m_platform.x; d.y = m_platform.y;
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[2]);
		m_platform_id = m_dir.add(d);
		return m_player_id.valid() && m_enemy_ids[0].valid() && m_enemy_ids[1].valid() &&
		       m_platform_id.valid();
	}

	void move_actor(scene::SpriteId id, eng::s16 x, eng::s16 y) {
		if (auto a = m_dir.actor(id)) {
			a->desc.x = static_cast<eng::s16>(x + eng::graphics::kSpriteScreenXOrigin);
			a->desc.y = y;
		}
	}

	bool build_frame(auto& backend) {
		eng::copper::SchedulerT<false> sched {m_copper_block};
		sched.emit_planes_display(eng::copper::kPalDiwStrt, eng::copper::kPalDiwStop,
					  eng::copper::kPalDdfStrt, eng::copper::kPalDdfStop, kBytesPerRow,
					  eng::graphics::composition::bplcon0_for(
						  eng::graphics::composition::SceneMode::Standard, kPlanes),
					  kPlanes, m_bitplane_block.mem_view_chip(), kBytesPerRow * 256u);
		sched.emit_palette(m_palette.color);
		sched.move(eng::copper::Register::DMACON,
			   static_cast<eng::u16>(eng::copper::DmaSetClear | eng::copper::DmaMaster |
						 eng::copper::DmaCopper | eng::copper::DmaBitplane |
						 eng::copper::DmaSprite));
		m_frame_plan.clear();
		if (!m_refreshed) m_report = m_dir.emit(m_frame_plan, m_ctx);
		m_refreshed = false;
		m_dir.present(sched, 32u);
		sched.end();
		m_copper_view = sched.chip_view();
		const bool ok = sched.ok();
		(void)backend.execute_frame_plan(m_frame_plan);
		return ok;
	}

	eng::Block<eng::PlaneTag> m_bitplane_block {};
	eng::Block<eng::SpriteTag> m_sprite_block {};
	eng::Block<eng::SpriteTag> m_cooked_block {};
	eng::Block<eng::CopperTag> m_copper_block {};
	eng::Block<eng::AudioTag> m_coin_sound {};
	eng::Block<eng::AudioTag> m_break_sound {};
	eng::audio::SfxMixer m_sfx {};
	eng::audio::SfxChannel m_voice[2] {};
	eng::u8 m_voice_next = 0u;
	eng::u16 m_sfx_played = 0u;
	eng::ChipView<eng::CopperTag> m_copper_view {};
	eng::graphics::BobTarget m_target {};
	eng::graphics::FramePlan m_frame_plan {};
	eng::Palette32 m_palette {{0x012, 0x134, 0x6cf, 0xff4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				   0, 0xfff, 0x9ff, 0x5df, 0x45b, 0x64f, 0x83f, 0xd4f,
				   0xfb4, 0xff3, 0xaf3, 0x5f4, 0x4f8, 0xf54, 0xaaa, 0xddd}};
	scene::SpriteDirector<4u, 4u, 2u, 2u, 16u, 4u> m_dir {};
	eng::graphics::Visual m_visuals[3] {};
	scene::VisualId m_visual_ids[3] {};
	scene::SpriteId m_player_id {}, m_enemy_ids[2] {}, m_platform_id {};
	eng::map::TileFlagView m_flags {};
	eng::map::TileCollisionView m_nav_collision {};
	eng::playfield::TileNavGrid<32u, 16u> m_nav {};
	SolidQ m_solid {};
	OneWayQ m_oneway {};
	scene::KinematicBody m_body {.x = 24, .y = 176, .w = 12u, .h = 16u};
	eng::s8 m_run_dir = 1;
	eng::input::InputAggregator m_input {};
	eng::u16 m_manual_frames = 0u;
	bool m_prev_fire = false;
	scene::MovingPlatform m_platform {.x = 120, .y = 132, .w = 16u, .h = 6u, .vx = 1,
					  .min_x = 96, .max_x = 184, .min_y = 132, .max_y = 132};
	EnemyAgent m_enemies[2] {};
	bool m_coin_taken[4] {};
	eng::u8 m_coins = 0u;
	eng::u8 m_broken = 0u;
	scene::SpriteLoadReport m_report {};
	scene::ActorEmitContext m_ctx {};
	eng::debug::HostHud m_host_hud {};
	eng::util::TextLine<96> m_hud_stats {};
	eng::u32 m_frame_counter = 0u;
	bool m_refreshed = false;
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = 320u;
	display.height = 256u;
	display.color_depth = kPlanes;
	display.buffers = 1u;
	display.palette = eng::Palette32 {};
	constexpr eng::MemoryConfig memory {256u * 1024u, 16u * 1024u, 8u * 1024u, 0u};
	PlatformNavDemo game {};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Active);
}
