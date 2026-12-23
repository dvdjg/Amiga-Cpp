// Demo 227: nivel G1.1 con colision de tiles, one-way, plataforma movil, monedas,
// bloques rompibles, enemigos con campo de flujo, HUD delta y SFX.
//
// La escena se escribe con la fachada de juego: `eng::amiga::run_demo` arranca el backend,
// declara el display y conduce el bucle; `FlatScrollLayer` (registrada con
// `app.add_scroll_layer`) posee el mundo bitmap con camara, la copperlist de doble buffer y
// la franja HUD inferior; `SpriteDirectorPass` (registrada con `app.add_sprite_pass`) emite y
// refresca los actores y publica sus placements HW. El juego no nombra el compositor, los
// bloques de mapa, el `takeover` ni `FramePlan`; solo mueve camara/actores y actualiza el HUD
// por diferencias (`HudTextRow`).
//
// Lanzar desde PowerShell con Git Bash:
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release

#include <eng/api/api.hpp>
#include <eng/api/assets.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/flat_scroll_layer.hpp>
#include <eng/graphics/sprite_manager.hpp>
#include <eng/graphics/sprite_writer.hpp>
#include <eng/hud/strip.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/platform/amiga/input_poll.hpp>

namespace {

namespace scene = eng::scene;

constexpr eng::u16 kWorldW = 640u;
constexpr eng::u16 kWorldH = 256u; // el bitmap del mundo incluye las filas de suelo bajo el HUD
constexpr eng::u16 kViewW = 320u;
constexpr eng::u16 kViewH = 208u;  // 13 filas de tile visibles; debajo va la franja HUD
constexpr eng::u16 kHudH = 48u;    // 208 + 48 = 256 lineas de display PAL
constexpr eng::u16 kRowBytes = kWorldW / 8u;
constexpr eng::u8 kPlanes = 2u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kCols = 40u;
constexpr eng::u8 kRows = 16u;     // 16 filas de flags (solo 13 caen en la ventana de juego)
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
eng::u16 g_flow_cost[2][512] {};
eng::u8 g_flow_dir[2][512] {};
eng::u8 g_nav_cells[2][320] {};

constexpr eng::u8 kCoinCells[8][2] = {
	{6, 8}, {9, 5}, {13, 4}, {16, 8}, {26, 8}, {29, 5}, {33, 4}, {36, 8}};

struct EnemyAgent {
	eng::s16 x = 0;
	eng::s16 y = 0;
	eng::s16 sx = 0;
	eng::s16 sy = 0;
	eng::u16 wait = 0u;
	eng::u8 screen = 0u;
};

struct PlatformNavDemo {
	static constexpr eng::SineTable<64, 64> m_sin {};
	using SolidQ = eng::playfield::TileBoxQuery<SolidFlags, 16u, 16u>;
	using OneWayQ = eng::playfield::OneWayTileQuery<OneWayFlags, 16u, 16u>;
	using Layer = eng::playfield::FlatScrollLayer<eng::amiga::AmigaBackend>;
	using Director = scene::SpriteDirector<4u, 4u, 2u, 2u, 16u, 4u>;
	using Pass = scene::SpriteDirectorPass<Director, Layer, eng::amiga::AmigaBackend>;

	/// Configura el nivel, la capa de scroll/HUD, los actores y el audio. Todo lo que reserva
	/// memoria lo hace por los servicios del `App` (`game_assets().create` para bloques de
	/// contenido Chip, `add_scroll_layer`/`add_sprite_pass` para motores y `audio_init` para
	/// el mixer); el juego no configura bancos ni compone Copper.
	void init(auto& app) {
		build_level();
		if (!build_navigation()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		// Bloques Chip de contenido (hojas de sprites, pool cocinado y muestras SFX). Los
		// `Block<Tag>` los posee el `Assets` del backend y se liberan con él.
		auto& assets = app.game_assets();
		m_sprite_block = assets.template create<eng::SpriteTag>(
			static_cast<eng::u32>(kSpriteWords) * 2u);
		m_cooked_block = assets.template create<eng::SpriteTag>(
			static_cast<eng::u32>(kCookedWords) * 2u);
		m_coin_sound = assets.template create<eng::AudioTag>(kCoinSoundLen);
		m_break_sound = assets.template create<eng::AudioTag>(kBreakSoundLen);
		if (!m_sprite_block.valid() || !m_cooked_block.valid() || !m_coin_sound.valid() ||
		    !m_break_sound.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		generate_square(m_coin_sound.view.data(), kCoinSoundLen, 4u);
		generate_square(m_break_sound.view.data(), kBreakSoundLen, 16u);
		for (eng::u8 i = 0u; i < 2u; ++i) m_voice[i] = -1;
		build_art();
		m_solid = SolidQ {.solid_tile = SolidFlags {&m_flags}, .world_w = kWorldW, .world_h = 208};
		m_oneway = OneWayQ {.one_way = OneWayFlags {&m_flags}, .world_w = kWorldW, .world_h = 208};
		if (!build_entities()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_dir.set_cooked_pool(m_cooked_block.mem_view_chip());
		// **Capa plana + HUD** (`FlatScrollLayer`): mundo 640x256 con ventana 320x208, 2 planos
		// interleaved y franja HUD de 48 lineas con la misma geometria (comparte BPLMOD). El
		// `App` la arranca (`begin` reserva y hace takeover) y la conduce tras cada `update`.
		m_layer.config() = {
			.world_w = kWorldW, .world_h = kWorldH, .view_w = kViewW, .view_h = kViewH,
			.planes = kPlanes, .fetch_bytes = 42u,
			.palette = eng::PaletteWords {m_palette.color, 32u}, .copper_bytes = 4096u};
		m_layer.hud_config() = {
			.strip = eng::hud::HudStripConfig {kWorldW, kHudH, kPlanes, 0u},
			.palette = eng::PaletteWords {m_hud_palette, 4u}, .enabled = true};
		if (!app.add_scroll_layer(m_layer)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Display);
			return;
		}
		// Contenido del mundo (bitmap) y HUD estatico (etiquetas/linea) sobre los lienzos ya
		// reservados por la capa; los valores del HUD se pintan por delta con `HudTextRow`.
		build_bitmap();
		build_hud_static();
		draw_hud_values();
		m_layer.set_camera(1);
		// **Pasada de sprites** (`SpriteDirectorPass`): el `App` la ejecuta antes de la capa
		// (emite/refresca actores y publica placements en `m_layer`); el juego no ve `FramePlan`.
		if (!app.add_sprite_pass(m_pass)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Display);
			return;
		}
		// **Audio del backend** (`AudioSystem`): el mixer se inicializa tras el takeover; los
		// SFX se disparan por `app.audio()` con presupuesto de 2 voces de juego.
		if (!app.audio_init()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		app.audio().set_master_volume(48u);
		app.audio().sfx().reset_counter();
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
		break_head_tiles(app);
		collect_coins(app);
		const bool on_hazard = m_flags.has(static_cast<eng::s32>(m_body.x + m_body.w / 2) / 16,
						   static_cast<eng::s32>(m_body.y + m_body.h - 1) / 16,
						   eng::map::TileFlag::Hazard);

		// Camara horizontal sigue al jugador; los sprites se colocan en pantalla y los
		// que salen del encuadre se aparcan en -32/336 (fuera de visible, HSTART valido).
		eng::s16 cam = static_cast<eng::s16>(m_body.x - 140);
		if (cam < 1) cam = 1;
		if (cam > static_cast<eng::s16>(kWorldW - kViewW)) cam = static_cast<eng::s16>(kWorldW - kViewW);
		m_layer.set_camera(cam, 0);
		const auto to_screen = [cam](eng::s16 wx) {
			eng::s16 x = static_cast<eng::s16>(wx - cam);
			if (x < -32) x = -32;
			if (x > 336) x = 336;
			return x;
		};
		move_actor(m_platform_id, to_screen(m_platform.x), m_platform.y);
		move_actor(m_player_id, to_screen(static_cast<eng::s16>(m_body.x - 2)), m_body.y);

		// Dos enemigos siguen el mismo campo de flujo hacia la celda (17,11).
		for (eng::u8 i = 0u; i < 2u; ++i) {
			step_enemy(m_enemies[i]);
			move_actor(m_enemy_ids[i], to_screen(m_enemies[i].x), m_enemies[i].y);
		}
		m_dir.tick(1u);
		if (m_hud_dirty) draw_hud_values();
		++m_frame_counter;
		m_host_hud.tick(m_frame_counter, eng::debug::prof_clock());
		if ((t & 15u) == 0u) {
			m_hud_stats.clear();
			m_hud_stats << (manual ? "MAN " : "AUTO ") << "C" << m_coins << "/8 B"
				    << m_broken << " SFX" << active_voices(app) << "/2 N"
				    << m_sfx_played << " MX" << app.audio().sfx().counter()
				    << (on_hazard ? " HAZ" : "");
			m_host_hud.draw(app.debug(), "227 PLATFORM NAV LEVEL",
					eng::debug::Version {1u, 0u}, m_frame_counter,
					eng::debug::prof_clock(), m_hud_stats.c_str());
		}
	}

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
			set_flag(32, y, eng::map::TileFlag::Solid);
			set_flag(33, y, eng::map::TileFlag::Solid);
		}
		for (eng::u8 x = 4u; x <= 8u; ++x) set_flag(x, 10, eng::map::TileFlag::OneWay);
		for (eng::u8 x = 24u; x <= 28u; ++x) set_flag(x, 10, eng::map::TileFlag::OneWay);
		for (eng::u8 x = 10u; x <= 14u; ++x) set_flag(x, 6, eng::map::TileFlag::OneWay);
		for (eng::u8 x = 30u; x <= 34u; ++x) set_flag(x, 6, eng::map::TileFlag::OneWay);
		for (eng::u8 y = 9u; y <= 11u; ++y) set_flag(1, y, eng::map::TileFlag::Ladder);
		for (eng::u8 y = 6u; y <= 11u; ++y) set_flag(18, y, eng::map::TileFlag::Ladder);
		for (eng::u8 y = 9u; y <= 11u; ++y) set_flag(21, y, eng::map::TileFlag::Ladder);
		for (eng::u8 y = 6u; y <= 11u; ++y) set_flag(38, y, eng::map::TileFlag::Ladder);
		set_flag(16, 11, eng::map::TileFlag::Hazard);
		set_flag(36, 11, eng::map::TileFlag::Hazard);
		static constexpr eng::u8 kBreakCols[4] = {10u, 15u, 30u, 35u};
		for (eng::u8 i = 0u; i < 4u; ++i) {
			set_flag(kBreakCols[i], 10, eng::map::TileFlag::Solid);
			set_flag(kBreakCols[i], 10, eng::map::TileFlag::Breakable);
		}
		m_flags.bind(eng::Span<const eng::u8> {g_cells, kCols * kRows}, kCols, kRows);
	}

	/// HUD estatico: linea superior y etiquetas; los valores (marcador/monedas/roturas) se
	/// pintan despues por `HudTextRow` (delta) y se actualizan solo cuando cambian.
	void build_hud_static() {
		eng::hud::HudDrawOp ops[6] {};
		eng::u8 n = 0u;
		const auto add_text = [&](eng::s16 x, eng::s16 y, const char* s, eng::u8 color) {
			eng::usize len = 0u;
			while (s[len] != '\0' && len < eng::hud::kHudTextMax) ++len;
			eng::hud::HudDrawOp& op = ops[n++];
			op.kind = eng::hud::HudOpKind::Text;
			op.color = color;
			op.box = eng::Box {x, y, static_cast<eng::u16>(len * 8u), 8u};
			(void)op.set_text(eng::Span<const char> {s, len});
		};
		eng::hud::HudDrawOp& line = ops[n++];
		line.kind = eng::hud::HudOpKind::Fill;
		line.color = 2u;
		line.box = eng::Box {0, 0, kViewW, 2u};
		add_text(16, 8, "SCORE", 1u);
		add_text(128, 8, "COINS", 1u);
		add_text(240, 8, "BRK", 1u);
		(void)m_layer.hud().apply(eng::Span<const eng::hud::HudDrawOp> {ops, n});
	}

	/// Formatea `value` con `count` digitos (relleno de ceros) y NUL. Solo se llama al
	/// cambiar un contador (no por frame): las divisiones u16 (`divu.w`) no entran en el bucle.
	static void format_digits(char* out, eng::u8 count, eng::u16 value) noexcept {
		for (eng::u8 i = 0u; i < count; ++i) {
			out[count - 1u - i] = static_cast<char>('0' + static_cast<char>(value % 10u));
			value = static_cast<eng::u16>(value / 10u);
		}
		out[count] = '\0';
	}

	/// Actualiza los valores del HUD por **diferencias**: cada `HudTextRow` repinta solo las
	/// celdas de 16 px cuyo par de glifos cambio (`draw_text_words`), sin limpiar la franja.
	void draw_hud_values() {
		m_hud_dirty = false;
		char score[7] {};
		char coins[3] {};
		char broken[2] {};
		format_digits(score, 6u, static_cast<eng::u16>(m_coins * 100u + m_broken * 50u));
		format_digits(coins, 2u, m_coins);
		format_digits(broken, 1u, m_broken);
		(void)m_hud_score.paint(m_layer.hud(), score);
		(void)m_hud_coins.paint(m_layer.hud(), coins);
		(void)m_hud_brk.paint(m_layer.hud(), broken);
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

	template <class App>
	eng::u8 active_voices(App& app) const {
		eng::u8 n = 0u;
		for (eng::u8 i = 0u; i < 2u; ++i) {
			if (m_voice[i] >= 0 && app.audio().sfx_playing(m_voice[i])) ++n;
		}
		return n;
	}

	/// Presupuesto de voces de juego: hasta 2 SFX simultaneos; si ambas estan ocupadas
	/// se roba por turnos la mas antigua (`m_voice_next`). Usa el mixer del backend.
	template <class App>
	void trigger_sfx(bool low, App& app) {
		auto& audio = app.audio();
		eng::u8 slot = 2u;
		for (eng::u8 i = 0u; i < 2u; ++i) {
			if (m_voice[i] < 0 || !audio.sfx_playing(m_voice[i])) {
				slot = i;
				break;
			}
		}
		if (slot == 2u) {
			slot = m_voice_next;
			audio.stop_sfx(m_voice[slot]);
		}
		m_voice_next = static_cast<eng::u8>((slot + 1u) & 1u);
		m_voice[slot] = audio.play_sfx(sound_sample(low), low ? 2 : 3,
					       eng::audio::LoopMode::Once);
		if (m_voice[slot] >= 0) ++m_sfx_played;
	}

	void clear_tile_bitmap(eng::u8 tx, eng::u8 ty) {
		eng::u8* const base = m_layer.field().bitmap().bytes().data();
		constexpr eng::u16 kRowStride = kRowBytes * kPlanes;
		for (eng::u16 y = static_cast<eng::u16>(ty * kTile);
		     y < static_cast<eng::u16>(ty * kTile + kTile); ++y) {
			for (eng::u8 pl = 0u; pl < kPlanes; ++pl) {
				eng::u8* const px = base + y * kRowStride + pl * kRowBytes + tx * 2u;
				px[0] = 0u;
				px[1] = 0u;
			}
		}
	}

	template <class App>
	void break_head_tiles(App& app) {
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
			m_hud_dirty = true;
			trigger_sfx(true, app);
		}
	}

	template <class App>
	void collect_coins(App& app) {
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
				m_hud_dirty = true;
				trigger_sfx(false, app);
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
		const eng::s16 local_x = static_cast<eng::s16>(e.x - static_cast<eng::s16>(e.screen * 320u));
		if (!m_nav[e.screen].index_at_pixel(local_x, e.y, kTile, kTile, cell)) {
			e.wait = 20u;
			return;
		}
		eng::s16 tx = 0;
		eng::s16 ty = 0;
		if (!m_nav[e.screen].flow_target(
				cell, eng::Span<const eng::u8> {g_flow_dir[e.screen], 512u}, kTile,
				kTile, tx, ty)) {
			e.wait = 40u;
			return;
		}
		tx = static_cast<eng::s16>(tx + static_cast<eng::s16>(e.screen * 320u));
		if (e.x < tx) e.x = static_cast<eng::s16>(e.x + (tx - e.x > 2 ? 2 : (tx - e.x)));
		else if (e.x > tx) e.x = static_cast<eng::s16>(e.x - (e.x - tx > 2 ? 2 : (e.x - tx)));
		if (e.y < ty) e.y = static_cast<eng::s16>(e.y + (ty - e.y > 2 ? 2 : (ty - e.y)));
		else if (e.y > ty) e.y = static_cast<eng::s16>(e.y - (e.y - ty > 2 ? 2 : (e.y - ty)));
	}

	/// Pinta el mundo de 640x256 (2 planos) desde los flags de tiles: fondo estrellado, tiles
	/// y monedas. Es contenido del nivel, no plomeria de display (la camara y la copperlist
	/// las conduce `FlatScrollLayer`).
	void build_bitmap() {
		eng::u8* const base = m_layer.field().bitmap().bytes().data();
		constexpr eng::u16 kRowStride = kRowBytes * kPlanes;
		for (eng::u16 i = 0u; i < kRowStride * kWorldH; ++i) base[i] = 0u;
		const eng::u8 solid = static_cast<eng::u8>(eng::map::TileFlag::Solid);
		for (eng::u8 ty = 0u; ty < kRows; ++ty) {
			for (eng::u8 tx = 0u; tx < kCols; ++tx) {
				const eng::u8 fl = m_flags.flags_at(tx, ty);
				if (fl == 0u) continue;
				const bool solid_top = (fl & solid) != 0u &&
					(ty == 0u || (m_flags.flags_at(tx, ty - 1u) & solid) == 0u);
				const bool brk = m_flags.has(tx, ty, eng::map::TileFlag::Breakable);
				for (eng::u16 ly = 0u; ly < kTile; ++ly) {
					eng::u16 p0 = 0u;
					eng::u16 p1 = 0u;
					for (eng::u16 lx = 0u; lx < kTile; ++lx) {
						eng::u8 color = 0u;
						if (brk) {
							color = ((ly & 7u) == 0u || lx == 0u || lx == 15u) ? 3u : 2u;
						} else if ((fl & solid) != 0u) {
							if (solid_top) color = 2u;
							else if ((ly & 7u) == 0u || (lx & 15u) == 0u) color = 0u;
							else color = 1u;
						} else if (m_flags.has(tx, ty, eng::map::TileFlag::OneWay)) {
							if (ly < 3u || (ly < 5u && (lx & 3u) == 0u)) color = 2u;
						} else if (m_flags.has(tx, ty, eng::map::TileFlag::Ladder)) {
							if (lx == 5u || lx == 10u || ly == 3u || ly == 10u) color = 3u;
						} else if (m_flags.has(tx, ty, eng::map::TileFlag::Hazard)) {
							if (ly >= 9u && ((lx + (ly - 9u) * 3u) & 3u) < 2u) color = 3u;
						}
						if ((color & 1u) != 0u) p0 = static_cast<eng::u16>(p0 | (0x8000u >> lx));
						if ((color & 2u) != 0u) p1 = static_cast<eng::u16>(p1 | (0x8000u >> lx));
					}
					const eng::u16 y = static_cast<eng::u16>(ty * kTile + ly);
					base[y * kRowStride + tx * 2u] = static_cast<eng::u8>(p0 >> 8u);
					base[y * kRowStride + tx * 2u + 1u] = static_cast<eng::u8>(p0 & 0xffu);
					base[y * kRowStride + kRowBytes + tx * 2u] = static_cast<eng::u8>(p1 >> 8u);
					base[y * kRowStride + kRowBytes + tx * 2u + 1u] = static_cast<eng::u8>(p1 & 0xffu);
				}
			}
		}
		// Estrellas dispersas (pocas) y monedas como rombos de 5 px.
		for (eng::u16 i = 0u; i < 96u; ++i) {
			const eng::u16 sx = static_cast<eng::u16>((i * 197u + 31u) % kWorldW);
			const eng::u16 sy = static_cast<eng::u16>((i * 71u + 13u) % 190u);
			const eng::u8 bit = static_cast<eng::u8>(0x80u >> (sx & 7u));
			const eng::u8 pl = static_cast<eng::u8>(i & 1u);
			base[sy * kRowStride + pl * kRowBytes + (sx >> 3u)] =
				static_cast<eng::u8>(base[sy * kRowStride + pl * kRowBytes + (sx >> 3u)] | bit);
		}
		static constexpr eng::s16 kCoinDx[13] = {0, -1, 0, 1, -2, -1, 0, 1, 2, -1, 0, 1, 0};
		static constexpr eng::s16 kCoinDy[13] = {-2, -1, -1, -1, 0, 0, 0, 0, 0, 1, 1, 1, 2};
		for (eng::u8 c = 0u; c < 8u; ++c) {
			const eng::s16 cx = static_cast<eng::s16>(kCoinCells[c][0] * kTile + 8);
			const eng::s16 cy = static_cast<eng::s16>(kCoinCells[c][1] * kTile + 8);
			for (eng::u8 k = 0u; k < 13u; ++k) {
				const eng::s16 px = static_cast<eng::s16>(cx + kCoinDx[k]);
				const eng::s16 py = static_cast<eng::s16>(cy + kCoinDy[k]);
				const eng::u8 bit = static_cast<eng::u8>(0x80u >> (px & 7u));
				base[py * kRowStride + (px >> 3u)] = static_cast<eng::u8>(
					base[py * kRowStride + (px >> 3u)] | bit);
				base[py * kRowStride + kRowBytes + (px >> 3u)] = static_cast<eng::u8>(
					base[py * kRowStride + kRowBytes + (px >> 3u)] | bit);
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
		// Dos rejillas de 20x16 (una por pantalla) para no cargar un heap de 1024 nodos en
		// la pila de 68k; cada enemigo sigue el flujo de su pantalla.
		for (eng::u8 s = 0u; s < 2u; ++s) {
			for (eng::u8 ty = 0u; ty < kRows; ++ty) {
				for (eng::u8 tx = 0u; tx < 20u; ++tx) {
					const eng::u8 gx = static_cast<eng::u8>(s * 20u + tx);
					g_nav_cells[s][ty * 20u + tx] =
						(g_cells[ty * kCols + gx] &
						 static_cast<eng::u8>(eng::map::TileFlag::Solid)) != 0u ? 1u : 0u;
				}
			}
			m_nav_collision[s].bind(eng::Span<const eng::u8> {g_nav_cells[s], 320u}, 20u, 16u);
			m_nav[s] = eng::playfield::TileNavGrid<32u, 16u> {};
			m_nav[s].tiles = m_nav_collision[s];
			if (!m_nav[s].build_flow(17, 11, eng::Span<eng::u16> {g_flow_cost[s], 512u},
						 eng::Span<eng::u8> {g_flow_dir[s], 512u})) {
				return false;
			}
			m_enemies[s].screen = s;
			m_enemies[s].sx = static_cast<eng::s16>((s * 20u + 2u) * kTile);
			m_enemies[s].sy = static_cast<eng::s16>(11u * kTile);
			m_enemies[s].x = m_enemies[s].sx;
			m_enemies[s].y = m_enemies[s].sy;
			m_enemies[s].wait = 0u;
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

	Layer m_layer {};
	eng::Block<eng::SpriteTag> m_sprite_block {};
	eng::Block<eng::SpriteTag> m_cooked_block {};
	eng::Block<eng::AudioTag> m_coin_sound {};
	eng::Block<eng::AudioTag> m_break_sound {};
	eng::audio::SfxChannel m_voice[2] {};
	eng::u8 m_voice_next = 0u;
	eng::u16 m_sfx_played = 0u;
	eng::Palette32 m_palette {{0x012, 0x134, 0x6cf, 0xff4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				   0, 0xfff, 0x9ff, 0x5df, 0x45b, 0x64f, 0x83f, 0xd4f,
				   0xfb4, 0xff3, 0xaf3, 0x5f4, 0x4f8, 0xf54, 0xaaa, 0xddd}};
	eng::u16 m_hud_palette[4] {0x012u, 0x6cfu, 0xff4u, 0xfffu};
	Director m_dir {};
	Pass m_pass {m_dir, m_layer};
	eng::graphics::Visual m_visuals[3] {};
	scene::VisualId m_visual_ids[3] {};
	scene::SpriteId m_player_id {}, m_enemy_ids[2] {}, m_platform_id {};
	eng::map::TileFlagView m_flags {};
	eng::map::TileCollisionView m_nav_collision[2] {};
	eng::playfield::TileNavGrid<32u, 16u> m_nav[2] {};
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
	eng::debug::HostHud m_host_hud {};
	eng::util::TextLine<96> m_hud_stats {};
	eng::hud::HudTextRow<8u> m_hud_score {16, 24, 3u};
	eng::hud::HudTextRow<8u> m_hud_coins {128, 24, 3u};
	eng::hud::HudTextRow<8u> m_hud_brk {240, 24, 3u};
	bool m_hud_dirty = true;
	eng::u32 m_frame_counter = 0u;
};

/// Instancia unica en BSS (la capa, el director y sus buffers no caben en la pila de main).
PlatformNavDemo g_game {};

} // namespace

int main() {
	// El display base de `App::start()` se declara chico (1 bit); la escena real la compone
	// `FlatScrollLayer::begin` (2 planos + HUD) con su `takeover` al registrarse la capa.
	eng::GameDisplay display {};
	display.width = kViewW;
	display.height = kWorldH;
	display.color_depth = 1u;
	return eng::amiga::run_demo(g_game, display, eng::amiga::VblankWait::Polling);
}
