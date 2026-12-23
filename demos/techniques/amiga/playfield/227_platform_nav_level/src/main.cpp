// Demo 227: nivel G1.1 con colision de tiles, one-way, plataforma movil, monedas,
// bloques rompibles, enemigos con campo de flujo, HUD delta y SFX.
//
// La escena se escribe con la fachada de juego: `eng::amiga::run_demo` arranca el backend,
// declara el display y conduce el bucle; `eng::BitmapStage` (planner §7: estrategia `Single`
// desde un `ScenePlan`, registrada en `app`) posee el mundo bitmap con camara, la copperlist de
// doble buffer y la franja HUD inferior; `SpriteDirectorPass` (registrada con
// `app.add_sprite_pass`) emite y refresca los actores y publica sus placements HW. El juego no
// nombra el compositor, `FlatScrollLayer`, los bloques de mapa, el `takeover` ni `FramePlan`;
// solo mueve camara/actores y actualiza el HUD por diferencias (`HudTextRow`).
//
// Lanzar desde PowerShell con Git Bash:
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release

#include <eng/api/api.hpp>
#include <eng/api/assets.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/version.hpp>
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
/// Dos poses por actor (cuerpo/base fija y piernas/tentáculos/propulsores desplazados
/// una columna); el director cambia DATA cada 8 frames con presupuesto acotado.
constexpr eng::graphics::Frame kAnimFrames[2] {
	{0u, 0u, 16u, 16u, 1u, 0u},
	{0u, 0u, 16u, 16u, 1u, 0u},
};

// Sprites HW de 16x16 (filas con 16 digitos hex: 0 = transparente, 1..F = color de sprite).
// Paleta de sprites: 1 blanco, 4 azul, 5 violeta, 6 magenta, 7 rosa, 8 naranja, 9 amarillo,
// A gris, B plata, D rojo.
const char* const kPlayerRows[16] = {
	"0000011111100000",
	"0000188888810000",
	"0000188888881000",
	"0000188999881000",
	"0000188999881000",
	"0000188888881000",
	"0000018888810000",
	"0000001111100000",
	"0000188888441000",
	"0000188888441000",
	"0000018888810000",
	"0000018888810000",
	"0000118888110000",
	"0000188008810000",
	"0000188008810000",
	"0000144004410000",
};
const char* const kEnemyRows[16] = {
	"0000015555100000",
	"0000155555510000",
	"0001555555551000",
	"0015555555555100",
	"0015577557755100",
	"0015599559955100",
	"0015577557755100",
	"0015555555555100",
	"0001555555551000",
	"0000155555510000",
	"0000015555100000",
	"0000016666100000",
	"0000164664610000",
	"0000164664610000",
	"0000016444610000",
	"0000001441000000",
};
const char* const kPlatformRows[16] = {
	"0000000000000000",
	"0011111111111100",
	"0122222222222210",
	"0133333333333310",
	"0122222222222210",
	"0122222222222210",
	"0013333333333100",
	"0000111111110000",
	"0000122002210000",
	"0000133003310000",
	"0000013223100000",
	"0000001110000000",
	"0000000000000000",
	"0000000000000000",
	"0000000000000000",
	"0000000000000000",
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
/// Crestas de las dos sierras del fondo por columna (se calculan una vez en `build_bitmap`;
/// así el pixel procedural no hace divisiones/modulos en el 68000).
eng::u16 g_far_ridge[kWorldW] {};
eng::u16 g_near_ridge[kWorldW] {};
/// Estrellas del fondo (bitmap 1 bpp de 640x74) generadas con LFSR en `build_bitmap`; una
/// función hash lineal por píxel producía rayas diagonales, no estrellas.
constexpr eng::u16 kStarW = kWorldW;
constexpr eng::u16 kStarH = 74u;
eng::u8 g_star_bits[(kStarW / 8u) * kStarH] {};

/// Medios bloques de rampa por celda (`g_slopes`): 0 sin rampa, `kSlopeUp` sube hacia
/// la derecha (`/`) y `kSlopeDown` baja hacia la derecha (`\`). La superficie se evalúa
/// por columna local 0..15; la colisión no trata la rampa como caja completa.
enum SlopeType : eng::s8 { kSlopeNone = 0, kSlopeUp = 1, kSlopeDown = 2 };
eng::s8 g_slopes[kCols * kRows] {};

/// Sello 16x16 ya empaquetado en dos planos (palabras de 16 px, MSB = píxel 0): pintar
/// un tile es fusionar 16 palabras por plano, no recorrer 256 píxeles.
struct TileStamp {
	eng::u16 mask[16] {};
	eng::u16 p0[16] {};
	eng::u16 p1[16] {};
};
enum TileStampId : eng::u8 {
	kStampSolidTop = 0, kStampSolidFill, kStampOneWay, kStampLadder, kStampHazard,
	kStampBreakable, kStampSlopeUp, kStampSlopeDown, kStampCount
};
TileStamp g_tile_stamps[kStampCount] {};

/// Fondo (cielo+sol+sierra) de las 12 celdas que pueden restaurarse al romper un bloque
/// o recoger una moneda; se cocina una vez y `clear_tile_bitmap` copia palabras.
struct BackdropStamp {
	eng::u16 p0[16] {};
	eng::u16 p1[16] {};
};
constexpr eng::u8 kRestoreCellCount = 12u;
constexpr eng::u8 kRestoreCells[kRestoreCellCount][2] = {
	{6, 8}, {9, 5}, {13, 4}, {16, 8}, {26, 8}, {29, 5}, {33, 4}, {36, 8},
	{10, 10}, {15, 10}, {30, 10}, {35, 10}};
BackdropStamp g_restore_cache[kRestoreCellCount] {};

constexpr eng::u8 kCoinCells[8][2] = {
	{6, 8}, {9, 5}, {13, 4}, {16, 8}, {26, 8}, {29, 5}, {33, 4}, {36, 8}};
constexpr eng::u8 kBreakCols[4] = {10u, 15u, 30u, 35u};

struct EnemyAgent {
	eng::s16 x = 0;
	eng::s16 y = 0;
	eng::s16 sx = 0;
	eng::s16 sy = 0;
	eng::s16 goal_x = 0; ///< siguiente celda objetivo del campo de flujo (px de mundo)
	eng::s16 goal_y = 0;
	eng::u16 wait = 0u;
	eng::u8 screen = 0u;
	bool has_goal = false; ///< hay objetivo cacheado del campo de flujo
};

struct PlatformNavDemo {
	static constexpr eng::SineTable<64, 64> m_sin {};
	using SolidQ = eng::playfield::TileBoxQuery<SolidFlags, 16u, 16u>;
	using OneWayQ = eng::playfield::OneWayTileQuery<OneWayFlags, 16u, 16u>;
	using Layer = eng::BitmapStage<eng::amiga::AmigaBackend>;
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
		// **Escenario bitmap + HUD propiedad del `App`** (`app.bitmap_stage()`): el planner
		// recibe un `ScenePlan` de una capa (`Single`) y deriva viewport/planos/paleta del
		// `ScrollPlan`; el juego no declara ni posee el motor y conserva solo un `Ref`.
		auto& stage = app.bitmap_stage();
		m_layer = stage;
		stage.config() = {
			.world_w = kWorldW, .world_h = kWorldH, .view_w = kViewW, .view_h = kViewH,
			.planes = kPlanes, .fetch_bytes = 42u,
			.palette = eng::PaletteWords {m_palette.color, 32u}, .copper_bytes = 4096u};
		stage.hud_config() = {
			.strip = eng::hud::HudStripConfig {kWorldW, kHudH, kPlanes, 0u},
			.palette = eng::PaletteWords {m_hud_palette, 4u}, .enabled = true};
		eng::playfield::ScrollPlan stage_plan {};
		stage_plan.viewport_w = kViewW;
		stage_plan.viewport_h = kViewH;
		stage_plan.planes = kPlanes;
		stage_plan.tile_w = kTile;
		stage_plan.tile_h = kTile;
		stage_plan.tilemap.palette = eng::PaletteWords {m_palette.color, 32u};
		eng::ScenePlan<2u> scene_plan {};
		(void)scene_plan.add(eng::LayerRole::Background, eng::LayerPlacement {}, stage_plan);
		if (!stage.begin(app, scene_plan)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Display);
			return;
		}
		// Contenido del mundo (bitmap) y HUD estatico (etiquetas/linea) sobre los lienzos ya
		// reservados por la capa; los valores del HUD se pintan por delta con `HudTextRow`.
		build_bitmap();
		build_hud_static();
		draw_hud_values();
		m_layer->set_camera(1);
		// **Pasada de sprites** (`SpriteDirectorPass`): se enlaza al host del `App` y el `App`
		// la ejecuta antes de la capa (emite/refresca actores y publica placements); el juego
		// no ve `FramePlan`.
		m_pass.bind(m_dir, stage);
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
		// Rampas: el cuerpo no choca contra la celda como caja (solo se apoya en la
		// superficie de la columna); si los pies quedan a <=4 px, se fija a la pendiente.
		snap_to_slope_surface();
		break_head_tiles(app);
		if (m_coins < 8u) collect_coins(app);
		const bool on_hazard = m_flags.has(static_cast<eng::s32>(m_body.x + m_body.w / 2) / 16,
						   static_cast<eng::s32>(m_body.y + m_body.h - 1) / 16,
						   eng::map::TileFlag::Hazard);

		// Camara horizontal sigue al jugador; los sprites se colocan en pantalla y los
		// que salen del encuadre se aparcan en -32/336 (fuera de visible, HSTART valido).
		eng::s16 cam = static_cast<eng::s16>(m_body.x - 140);
		if (cam < 1) cam = 1;
		if (cam > static_cast<eng::s16>(kWorldW - kViewW)) cam = static_cast<eng::s16>(kWorldW - kViewW);
		m_layer->set_camera(cam, 0);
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
		if (m_hud_dirty) draw_hud_values();
		// Animación multipose: avanza el estado lógico cada 8 frames; la pasada de
		// sprites refresca solo la DATA de los actores (sin reemitir canales).
		if (m_frame_counter != 0u && (m_frame_counter & 7u) == 0u) m_dir.tick(1u);
		++m_frame_counter;
		m_host_hud.tick(m_frame_counter, eng::debug::prof_clock());
		// El overlay de host se redibuja cada 256 frames (~5,1 s): `HostHud::draw` cruza a
		// UaeLib y puede costar un VBlank; `tick` cada frame mantiene la ventana de fps (la
		// misma regla que DT-052 en 500_caverna).
		if ((t & 255u) == 0u) {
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
		for (eng::u16 i = 0u; i < kCols * kRows; ++i) {
			g_cells[i] = 0u;
			g_slopes[i] = kSlopeNone;
		}
		for (eng::u8 y = 12u; y < kRows; ++y) {
			for (eng::u8 x = 0u; x < kCols; ++x) set_flag(x, y, eng::map::TileFlag::Solid);
		}
		// Rampas inclinadas integradas en el suelo (suben/bajan 16 px en 16 px): dos
		// colinas de una celda de alto en las zonas libres bajo las plataformas.
		g_slopes[11u * kCols + 8u] = kSlopeUp;
		g_slopes[11u * kCols + 9u] = kSlopeDown;
		g_slopes[11u * kCols + 26u] = kSlopeUp;
		g_slopes[11u * kCols + 27u] = kSlopeDown;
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
		(void)m_layer->hud().apply(eng::Span<const eng::hud::HudDrawOp> {ops, n});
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
		(void)m_hud_score.paint(m_layer->hud(), score);
		(void)m_hud_coins.paint(m_layer->hud(), coins);
		(void)m_hud_brk.paint(m_layer->hud(), broken);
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

	/// Escribe un píxel del mundo bitmap interleaved de 2 planos (`color` 0..3).
	static void write_pixel(eng::u8* base, eng::u16 x, eng::u16 y, eng::u8 color) noexcept {
		constexpr eng::u16 kRowStride = kRowBytes * kPlanes;
		const eng::u8 mask = static_cast<eng::u8>(0x80u >> (x & 7u));
		const eng::u16 byte_col = static_cast<eng::u16>(x >> 3u);
		eng::u8* const row = base + y * kRowStride + byte_col;
		row[0] = static_cast<eng::u8>((row[0] & ~mask) | ((color & 1u) != 0u ? mask : 0u));
		row[kRowBytes] = static_cast<eng::u8>(
			(row[kRowBytes] & ~mask) | ((color & 2u) != 0u ? mask : 0u));
	}

	/// Patrón de tramado ordenado 4x4 (Bayer) para el degradado del cielo.
	static constexpr eng::u8 kDither4[16] = {0u, 8u, 2u, 10u, 12u, 4u, 14u, 6u,
						 3u, 11u, 1u, 9u, 15u, 7u, 13u, 5u};

	/// **Fondo procedural del mundo** (640x256, 4 colores): cielo de atardecer en tramado
	/// ordenado, estrellas, sol con halo y dos sierras (lejana y cercana) tras el horizonte.
	/// Función pura de la coordenada: regenerar una celda tras romper/recoger restaura el
	/// paisaje exacto (sin huecos negros).
	static eng::u8 backdrop_color(eng::u16 x, eng::u16 y) noexcept {
		const eng::u8 t = kDither4[((y & 3u) << 2u) | (x & 3u)];
		eng::u8 c = 0u;
		if (y < 48u) {
			c = static_cast<eng::u16>(t) * 3u < y ? 1u : 0u;
		} else if (y < 120u) {
			c = static_cast<eng::u16>(t) * 4u < (y - 48u) ? 2u : 1u;
		} else if (y < 186u) {
			c = static_cast<eng::u16>(t) * 3u < (y - 140u) ? 3u : 2u;
		} else {
			c = 3u;
		}
		if (y < kStarH) {
			const eng::u16 row = static_cast<eng::u16>(y * (kStarW / 8u));
			if ((g_star_bits[row + (x >> 3u)] & (0x80u >> (x & 7u))) != 0u) {
				c = 3u;
			}
		}
		// Sol romboidal (sin multiplicaciones 32-bit en el 68000) con halo tramado.
		eng::s32 dx = static_cast<eng::s32>(x) - 160;
		if (dx < 0) dx = -dx;
		eng::s32 dy = static_cast<eng::s32>(y) - 58;
		if (dy < 0) dy = -dy;
		const eng::s32 d = dx + dy;
		if (d <= 26) c = 3u;
		else if (d <= 38 && ((x ^ y) & 1u) == 0u) c = 2u;
		else if (d <= 50 && ((x + y) & 3u) == 0u) c = 1u;
		const eng::u16 far_ridge = g_far_ridge[x];
		if (y >= far_ridge && y < 192u) c = (y < far_ridge + 2u) ? 2u : 1u;
		const eng::u16 near_ridge = g_near_ridge[x];
		if (y >= near_ridge && y < 192u) c = (y < near_ridge + 2u) ? 2u : 0u;
		return c;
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
		for (eng::u8 c = 0u; c < 8u; ++c) {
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
				e.has_goal = false;
			}
			return;
		}
		// **Objetivo cacheado**: el campo de flujo se consulta al llegar a la celda o al
		// arrancar, no cada frame; el enemigo avanza 2 px/frame hacia `goal_x/goal_y`.
		if (!e.has_goal) {
			eng::u16 cell = 0u;
			const eng::s16 local_x =
				static_cast<eng::s16>(e.x - static_cast<eng::s16>(e.screen * 320u));
			if (!m_nav[e.screen].index_at_pixel(local_x, e.y, kTile, kTile, cell)) {
				e.wait = 20u;
				return;
			}
			eng::s16 tx = 0;
			eng::s16 ty = 0;
			if (!m_nav[e.screen].flow_target(
					cell, eng::Span<const eng::u8> {g_flow_dir[e.screen], 512u},
					kTile, kTile, tx, ty)) {
				e.wait = 40u;
				return;
			}
			e.goal_x = static_cast<eng::s16>(tx + static_cast<eng::s16>(e.screen * 320u));
			e.goal_y = ty;
			e.has_goal = true;
		}
		eng::s16 tx = e.goal_x;
		eng::s16 ty = e.goal_y;
		if (e.x < tx) e.x = static_cast<eng::s16>(e.x + (tx - e.x > 2 ? 2 : (tx - e.x)));
		else if (e.x > tx) e.x = static_cast<eng::s16>(e.x - (e.x - tx > 2 ? 2 : (e.x - tx)));
		if (e.y < ty) e.y = static_cast<eng::s16>(e.y + (ty - e.y > 2 ? 2 : (ty - e.y)));
		else if (e.y > ty) e.y = static_cast<eng::s16>(e.y - (e.y - ty > 2 ? 2 : (e.y - ty)));
		if (e.x == tx && e.y == ty) e.has_goal = false;
	}

	/// Altura local (0..15) de la superficie de una rampa en la columna `lx`.
	static constexpr eng::u8 slope_top(eng::s8 kind, eng::u8 lx) noexcept {
		return kind == kSlopeUp ? static_cast<eng::u8>(15u - lx) : lx;
	}

	/// Superficie superior (px de mundo) de la primera celda sólida o rampa en la columna
	/// `x`; las plataformas one-way no se incluyen (no soportan este sondeo).
	[[nodiscard]] eng::s32 solid_surface_at(eng::s32 x) const noexcept {
		if (x < 0 || x >= static_cast<eng::s32>(kWorldW)) return -1;
		const eng::s32 tx = x / kTile;
		const eng::u8 lx = static_cast<eng::u8>(x & 15);
		for (eng::s32 ty = 0; ty < static_cast<eng::s32>(kRows); ++ty) {
			const eng::u32 idx = static_cast<eng::u32>(ty) * kCols + tx;
			if (g_slopes[idx] != kSlopeNone) {
				return ty * kTile + slope_top(g_slopes[idx], lx);
			}
			if ((g_cells[idx] & static_cast<eng::u8>(eng::map::TileFlag::Solid)) != 0u) {
				return ty * kTile;
			}
		}
		return -1;
	}

	/// Fija al cuerpo en la rampa (o suelo) cuando los pies están a <=4 px de la superficie;
	/// permite subir y bajar pendientes sin atravesar el triángulo sólido. La caja descansa
	/// en la superficie más alta de su anchura (contacto en el borde que sube).
	void snap_to_slope_surface() noexcept {
		if (m_body.vy < 0) return; // en ascenso no se engancha a la pendiente
		const eng::s32 bottom = static_cast<eng::s32>(m_body.y) + m_body.h;
		eng::s32 support = -1;
		for (eng::s32 px = m_body.x; px < static_cast<eng::s32>(m_body.x) + m_body.w; ++px) {
			const eng::s32 sy = solid_surface_at(px);
			if (sy >= bottom - 4 && sy <= bottom + 3 && (support < 0 || sy < support)) {
				support = sy;
			}
		}
		if (support >= 0) {
			m_body.y = static_cast<eng::s16>(support - m_body.h);
			if (m_body.vy > 0) m_body.vy = 0;
			m_body.contacts |= scene::contact_down;
		}
	}

	/// Empaqueta el fondo de una celda 16x16 en dos palabras por fila (16 píxeles/word).
	void backdrop_cell_words(eng::u16 tx, eng::u16 ty, eng::u16* out0, eng::u16* out1) const {
		for (eng::u16 ly = 0u; ly < kTile; ++ly) {
			eng::u16 p0 = 0u;
			eng::u16 p1 = 0u;
			const eng::u16 y = static_cast<eng::u16>(ty * kTile + ly);
			const eng::u16 x0 = static_cast<eng::u16>(tx * kTile);
			for (eng::u16 lx = 0u; lx < kTile; ++lx) {
				const eng::u8 c = backdrop_color(static_cast<eng::u16>(x0 + lx), y);
				const eng::u16 bit = static_cast<eng::u16>(0x8000u >> lx);
				if ((c & 1u) != 0u) p0 = static_cast<eng::u16>(p0 | bit);
				if ((c & 2u) != 0u) p1 = static_cast<eng::u16>(p1 | bit);
			}
			out0[ly] = p0;
			out1[ly] = p1;
		}
	}

	/// Escribe las palabras de una celda en el bitmap interleaved (2 planos).
	void write_cell_words(eng::u8* base, eng::u16 tx, eng::u16 ty, const eng::u16* p0,
			      const eng::u16* p1) const {
		constexpr eng::u16 kRowStride = kRowBytes * kPlanes;
		for (eng::u16 ly = 0u; ly < kTile; ++ly) {
			const eng::u32 row = static_cast<eng::u32>(ty * kTile + ly) * kRowStride;
			const eng::u32 off0 = row + tx * 2u;
			const eng::u32 off1 = off0 + kRowBytes;
			base[off0] = static_cast<eng::u8>(p0[ly] >> 8u);
			base[off0 + 1u] = static_cast<eng::u8>(p0[ly] & 0xffu);
			base[off1] = static_cast<eng::u8>(p1[ly] >> 8u);
			base[off1 + 1u] = static_cast<eng::u8>(p1[ly] & 0xffu);
		}
	}

	[[nodiscard]] static eng::s8 restore_slot(eng::u8 tx, eng::u8 ty) noexcept {
		for (eng::u8 i = 0u; i < kRestoreCellCount; ++i) {
			if (kRestoreCells[i][0] == tx && kRestoreCells[i][1] == ty) {
				return static_cast<eng::s8>(i);
			}
		}
		return -1;
	}

	/// Cocina una vez los sellos 16x16 de cada tipo de tile: el nivel se pinta luego con
	/// 16 operaciones de palabra por plano en vez de 256 píxeles por celda.
	static void put_stamp_pixel(TileStamp& st, eng::u16 lx, eng::u16 ly, eng::u8 color) {
		if (color == 0xffu) return;
		const eng::u16 bit = static_cast<eng::u16>(0x8000u >> lx);
		st.mask[ly] = static_cast<eng::u16>(st.mask[ly] | bit);
		if ((color & 1u) != 0u) st.p0[ly] = static_cast<eng::u16>(st.p0[ly] | bit);
		if ((color & 2u) != 0u) st.p1[ly] = static_cast<eng::u16>(st.p1[ly] | bit);
	}

	static void build_tile_stamps() {
		for (eng::u16 i = 0u; i < kStampCount; ++i) {
			g_tile_stamps[i] = TileStamp {};
		}
		for (eng::u16 ly = 0u; ly < kTile; ++ly) {
			for (eng::u16 lx = 0u; lx < kTile; ++lx) {
				// Roca sólida con textura de ladrillo/musgo (borde superior iluminado).
				const bool mortar = (ly % 5u) == 0u ||
					((lx + ((ly / 5u) & 1u) * 8u) & 15u) == 0u;
				const eng::u8 stone = mortar ? 0u :
					((((lx >> 2u) + (ly >> 2u)) & 1u) != 0u ? 1u : 2u);
				const eng::u8 top = ly < 2u ? 3u : (ly < 5u ? (((lx + ly) & 1u) != 0u ? 2u : 3u) : stone);
				put_stamp_pixel(g_tile_stamps[kStampSolidTop], lx, ly, top);
				eng::u8 fill = stone;
				if ((lx == 2u || lx == 13u) && (ly == 7u || ly == 13u)) fill = 2u;
				put_stamp_pixel(g_tile_stamps[kStampSolidFill], lx, ly, fill);
				// Plataforma de madera one-way.
				eng::u8 wood = 0xffu;
				if (ly < 2u) wood = 3u;
				else if (ly < 5u) wood = (lx % 8u) == 0u ? 0u : 2u;
				else if (ly < 9u && (lx == 3u || lx == 6u || lx == 9u || lx == 12u)) {
					wood = ((ly & 1u) != 0u) ? 1u : 2u;
				}
				put_stamp_pixel(g_tile_stamps[kStampOneWay], lx, ly, wood);
				// Escalera de mano.
				eng::u8 ladder = 0xffu;
				if (lx == 3u || lx == 11u) ladder = 3u;
				else if (lx == 4u || lx == 12u) ladder = 2u;
				else if (ly % 5u == 2u && lx > 4u && lx < 11u) ladder = 2u;
				put_stamp_pixel(g_tile_stamps[kStampLadder], lx, ly, ladder);
				// Pinchos.
				eng::u8 hazard = 0xffu;
				if (ly >= 6u) {
					const eng::u8 u = static_cast<eng::u8>(lx & 7u);
					const eng::u16 h = u < 4u ? static_cast<eng::u16>(2u + u) :
						static_cast<eng::u16>(10u - u);
					if (ly >= static_cast<eng::u16>(16u - h)) {
						hazard = ly < static_cast<eng::u16>(18u - h) ? 3u : 2u;
					}
				}
				put_stamp_pixel(g_tile_stamps[kStampHazard], lx, ly, hazard);
				// Bloque rompible con remaches.
				eng::u8 brk = 0xffu;
				{
					const bool edge = lx == 0u || lx == 15u || ly == 0u || ly == 15u;
					const bool bm = (ly % 5u) == 2u ||
						((lx + ((ly / 5u) & 1u) * 8u) & 15u) == 0u;
					const bool bolt = (lx == 3u || lx == 12u) && (ly == 3u || ly == 12u);
					eng::u8 c = bolt ? 0u : (edge ? 3u : (bm ? 0u : 2u));
					if (!edge && !bm && !bolt && ly < 5u && lx > 3u && lx < 12u) c = 3u;
					brk = c;
				}
				put_stamp_pixel(g_tile_stamps[kStampBreakable], lx, ly, brk);
				// Rampas: triángulo sólido bajo la diagonal, con borde superior iluminado.
				const eng::u8 up_top = static_cast<eng::u8>(15u - lx);
				const eng::u8 down_top = static_cast<eng::u8>(lx);
				if (ly >= up_top) {
					const eng::u8 c = ly == up_top ? 3u :
						(ly == up_top + 1u ? 2u : (((((lx + ly) & 3u) == 0u) ? 0u :
						((((lx >> 2u) + (ly >> 2u)) & 1u) != 0u ? 1u : 2u))));
					put_stamp_pixel(g_tile_stamps[kStampSlopeUp], lx, ly, c);
				}
				if (ly >= down_top) {
					const eng::u8 c = ly == down_top ? 3u :
						(ly == down_top + 1u ? 2u : (((((lx + ly) & 3u) == 0u) ? 0u :
						((((lx >> 2u) + (ly >> 2u)) & 1u) != 0u ? 1u : 2u))));
					put_stamp_pixel(g_tile_stamps[kStampSlopeDown], lx, ly, c);
				}
			}
		}
	}

	/// Restaura el fondo del área de una celda que se rompió/recogió: copia 16 palabras por
	/// plano desde la caché cocinada (sin divisiones ni bucle de píxeles en gameplay).
	void clear_tile_bitmap(eng::u8 tx, eng::u8 ty) {
		const eng::s8 slot = restore_slot(tx, ty);
		if (slot < 0) return;
		eng::u8* const base = m_layer->field().bitmap().bytes().data();
		const BackdropStamp& st = g_restore_cache[slot];
		write_cell_words(base, tx, ty, st.p0, st.p1);
	}

	/// Fondo del mundo: se cocina una vez en init por celdas de 16 px (palabras de plano);
	/// los tiles se estampan con sellos de 16 palabras y el gameplay solo restaura desde la
	/// caché de 12 celdas (monedas/bloques). Coste por frame del paisaje: cero.
	void build_bitmap() {
		eng::u8* const base = m_layer->field().bitmap().bytes().data();
		constexpr eng::u16 kRowStride = kRowBytes * kPlanes;
		// Estrellas del cielo: 96 posiciones pseudoaleatorias (LFSR) en la franja superior.
		for (eng::u16 i = 0u; i < static_cast<eng::u16>(sizeof(g_star_bits)); ++i) {
			g_star_bits[i] = 0u;
		}
		{
			eng::u16 seed = 0xACE1u;
			for (eng::u16 i = 0u; i < 96u; ++i) {
				seed ^= static_cast<eng::u16>(seed << 7u);
				seed ^= static_cast<eng::u16>(seed >> 9u);
				seed ^= static_cast<eng::u16>(seed << 8u);
				const eng::u16 sx = static_cast<eng::u16>(seed % kStarW);
				seed ^= static_cast<eng::u16>(seed << 7u);
				seed ^= static_cast<eng::u16>(seed >> 9u);
				seed ^= static_cast<eng::u16>(seed << 8u);
				const eng::u16 sy = static_cast<eng::u16>(seed % kStarH);
				g_star_bits[sy * (kStarW / 8u) + (sx >> 3u)] = static_cast<eng::u8>(
					g_star_bits[sy * (kStarW / 8u) + (sx >> 3u)] | (0x80u >> (sx & 7u)));
			}
		}
		// Crestas de las sierras por columna (una vez; el fondo por celda solo consulta).
		for (eng::u16 x = 0u; x < kWorldW; ++x) {
			const eng::u16 fx = static_cast<eng::u16>(x % 160u);
			const eng::u16 fd = fx < 80u ? fx : static_cast<eng::u16>(160u - fx);
			g_far_ridge[x] = static_cast<eng::u16>(178u - ((80u - fd) * 46u) / 80u);
			const eng::u16 nx = static_cast<eng::u16>((x + 71u) % 224u);
			const eng::u16 nd = nx < 112u ? nx : static_cast<eng::u16>(224u - nx);
			g_near_ridge[x] = static_cast<eng::u16>(190u - ((112u - nd) * 30u) / 112u);
		}
		// Caché de fondo para las celdas que el gameplay puede limpiar (monedas/bloques).
		for (eng::u8 i = 0u; i < kRestoreCellCount; ++i) {
			backdrop_cell_words(kRestoreCells[i][0], kRestoreCells[i][1],
					    g_restore_cache[i].p0, g_restore_cache[i].p1);
		}
		// 1) Fondo por celdas de 16 píxeles, empaquetado en dos palabras por fila.
		for (eng::u16 ty = 0u; ty < kRows; ++ty) {
			for (eng::u16 tx = 0u; tx < kCols; ++tx) {
				const eng::s8 slot = restore_slot(static_cast<eng::u8>(tx), static_cast<eng::u8>(ty));
				if (slot >= 0) {
					const BackdropStamp& st = g_restore_cache[slot];
					write_cell_words(base, tx, ty, st.p0, st.p1);
				} else {
					eng::u16 p0[16];
					eng::u16 p1[16];
					backdrop_cell_words(tx, ty, p0, p1);
					write_cell_words(base, tx, ty, p0, p1);
				}
			}
		}
		// 2) Tiles del nivel con sellos 16x16 ya cocinados: 16 fusiones de palabra por plano.
		build_tile_stamps();
		for (eng::u16 ty = 0u; ty < kRows; ++ty) {
			for (eng::u16 tx = 0u; tx < kCols; ++tx) {
				const eng::u32 idx = static_cast<eng::u32>(ty) * kCols + tx;
				const eng::u8 fl = m_flags.flags_at(tx, ty);
				if (g_slopes[idx] != kSlopeNone) {
					const TileStamp& st = g_tile_stamps[g_slopes[idx] == kSlopeUp
						? kStampSlopeUp : kStampSlopeDown];
					for (eng::u16 ly = 0u; ly < kTile; ++ly) {
						const eng::u32 row = static_cast<eng::u32>(ty * kTile + ly) * kRowStride + tx * 2u;
						const eng::u16 c0 = static_cast<eng::u16>(
							(static_cast<eng::u16>(base[row]) << 8u) | base[row + 1u]);
						const eng::u16 c1 = static_cast<eng::u16>(
							(static_cast<eng::u16>(base[row + kRowBytes]) << 8u) |
							base[row + kRowBytes + 1u]);
						const eng::u16 n0 = static_cast<eng::u16>((c0 & ~st.mask[ly]) | st.p0[ly]);
						const eng::u16 n1 = static_cast<eng::u16>((c1 & ~st.mask[ly]) | st.p1[ly]);
						base[row] = static_cast<eng::u8>(n0 >> 8u);
						base[row + 1u] = static_cast<eng::u8>(n0 & 0xffu);
						base[row + kRowBytes] = static_cast<eng::u8>(n1 >> 8u);
						base[row + kRowBytes + 1u] = static_cast<eng::u8>(n1 & 0xffu);
					}
					continue;
				}
				if (fl == 0u) continue;
				const eng::u8 solid_bit = static_cast<eng::u8>(eng::map::TileFlag::Solid);
				enum { kNone = -1, kTop = 0, kFill, kOneWay, kLadder, kHazard, kBrk };
				eng::s8 stamp_id = kNone;
				if (m_flags.has(tx, ty, eng::map::TileFlag::Breakable)) stamp_id = kBrk;
				else if ((fl & solid_bit) != 0u) {
					const bool solid_top = ty == 0u ||
						(m_flags.flags_at(tx, static_cast<eng::s8>(ty) - 1) & solid_bit) == 0u;
					stamp_id = solid_top ? kTop : kFill;
				} else if (m_flags.has(tx, ty, eng::map::TileFlag::OneWay)) stamp_id = kOneWay;
				else if (m_flags.has(tx, ty, eng::map::TileFlag::Ladder)) stamp_id = kLadder;
				else if (m_flags.has(tx, ty, eng::map::TileFlag::Hazard)) stamp_id = kHazard;
				if (stamp_id == kNone) continue;
				const TileStamp& st = g_tile_stamps[stamp_id];
				for (eng::u16 ly = 0u; ly < kTile; ++ly) {
					const eng::u32 row = static_cast<eng::u32>(ty * kTile + ly) * kRowStride + tx * 2u;
					const eng::u16 c0 = static_cast<eng::u16>(
						(static_cast<eng::u16>(base[row]) << 8u) | base[row + 1u]);
					const eng::u16 c1 = static_cast<eng::u16>(
						(static_cast<eng::u16>(base[row + kRowBytes]) << 8u) |
						base[row + kRowBytes + 1u]);
					const eng::u16 n0 = static_cast<eng::u16>((c0 & ~st.mask[ly]) | st.p0[ly]);
					const eng::u16 n1 = static_cast<eng::u16>((c1 & ~st.mask[ly]) | st.p1[ly]);
					base[row] = static_cast<eng::u8>(n0 >> 8u);
					base[row + 1u] = static_cast<eng::u8>(n0 & 0xffu);
					base[row + kRowBytes] = static_cast<eng::u8>(n1 >> 8u);
					base[row + kRowBytes + 1u] = static_cast<eng::u8>(n1 & 0xffu);
				}
			}
		}
		// 3) Monedas de oro (8): anillo brillante de 9x9 con brillo interior.
		for (eng::u8 c = 0u; c < 8u; ++c) {
			const eng::s16 cx = static_cast<eng::s16>(kCoinCells[c][0] * kTile + 8);
			const eng::s16 cy = static_cast<eng::s16>(kCoinCells[c][1] * kTile + 8);
			for (eng::s16 dy = -4; dy <= 4; ++dy) {
				for (eng::s16 dx = -4; dx <= 4; ++dx) {
					const eng::s16 r2 = static_cast<eng::s16>(dx * dx + dy * dy);
					if (r2 > 20) continue;
					eng::u8 color = r2 >= 9 ? 3u : 2u;
					if (dx <= -1 && dy <= -1 && r2 <= 8) color = 3u;
					write_pixel(base, static_cast<eng::u16>(cx + dx),
						    static_cast<eng::u16>(cy + dy), color);
				}
			}
		}
	}

	/// Paleta alternativa para el segundo enemigo (misma silueta, colores distintos): cuerpo
	/// verde, ojos rojos/grises, tentáculos teal.
	static constexpr char alt_enemy_digit(char c) noexcept {
		return c == '5' ? 'B' : c == '7' ? 'D' : c == '9' ? 'E' : c == '6' ? 'C' :
		       c == '4' ? 'C' : c;
	}

	template <eng::u8 Planes>
	static eng::graphics::Visual build_sprite(eng::u16* dst, const char* const* rows,
						  bool alt_enemy = false,
						  eng::u8 anim_from_row = 16u) {
		constexpr eng::usize kFrameWords = static_cast<eng::usize>(kTile) * Planes;
		eng::graphics::Visual visual {};
		for (eng::u8 pose = 0u; pose < 2u; ++pose) {
			eng::graphics::HwSpriteWriter<Planes> writer(
				eng::Span<eng::u16> {dst + pose * kFrameWords, kFrameWords}, kTile);
			for (eng::u16 y = 0u; y < kTile; ++y) {
				for (eng::u16 x = 0u; x < kTile; ++x) {
					const char ch = alt_enemy ? alt_enemy_digit(rows[y][x]) : rows[y][x];
					eng::u16 px = x;
					if (pose != 0u && y >= anim_from_row) {
						const eng::s16 shifted = static_cast<eng::s16>(x) +
									 (((y & 1u) != 0u) ? 1 : -1);
						if (shifted < 0 || shifted >= static_cast<eng::s16>(kTile)) continue;
						px = static_cast<eng::u16>(shifted);
					}
					writer.set_pixel(px, y, hex_digit(ch));
				}
			}
			if (pose == 0u) visual = writer.visual();
		}
		visual.pixels = eng::Span<const eng::u16> {dst, kFrameWords * 2u};
		visual.frame_count = 2u;
		visual.frame_stride = static_cast<eng::u32>(kFrameWords * 2u);
		return visual;
	}

	void build_art() {
		eng::u16* const words = m_sprite_block.view.as_words().data();
		// Dos frames por sprite: 4 planos = 64 words/frame; 2 planos = 32 words/frame.
		m_visuals[0] = build_sprite<4u>(words, kPlayerRows, false, 12u);
		m_visuals[1] = build_sprite<4u>(words + 128u, kEnemyRows, false, 11u);
		m_visuals[2] = build_sprite<2u>(words + 256u, kPlatformRows, false, 8u);
		m_visuals[3] = build_sprite<4u>(words + 320u, kEnemyRows, true, 11u);
		auto& assets = m_dir.assets();
		for (eng::u8 v = 0u; v < 4u; ++v) m_visual_ids[v] = assets.add_visual(m_visuals[v]);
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
		d.animation = &m_anim;
		m_player_id = m_dir.add(d);
		for (eng::u8 i = 0u; i < 2u; ++i) {
			d.hint.channel = static_cast<eng::u8>(2u + i * 2u);
			d.x = m_enemies[i].x; d.y = m_enemies[i].y;
			// Dos enemigos con la misma silueta y paletas diferenciadas (violeta / verde).
			d.content = scene::SpriteVisualRef::simple(m_visual_ids[i == 0u ? 1u : 3u]);
			d.animation = &m_anim;
			m_enemy_ids[i] = m_dir.add(d);
		}
		d.hint.channel = 6u;
		d.x = m_platform.x; d.y = m_platform.y;
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[2]);
		d.animation = &m_anim;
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

	/// Observador del escenario que **posee el `App`** (`app.bitmap_stage()`), no el juego.
	eng::Ref<Layer> m_layer {};
	eng::Block<eng::SpriteTag> m_sprite_block {};
	eng::Block<eng::SpriteTag> m_cooked_block {};
	eng::Block<eng::AudioTag> m_coin_sound {};
	eng::Block<eng::AudioTag> m_break_sound {};
	eng::audio::SfxChannel m_voice[2] {};
	eng::u8 m_voice_next = 0u;
	eng::u16 m_sfx_played = 0u;
	eng::Palette32 m_palette {{0x114, 0x735, 0xf84, 0xffd, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				   0, 0xfff, 0xfb4, 0xff3, 0x45b, 0x64f, 0x83f, 0xd4f,
				   0xfb4, 0xff3, 0xaf3, 0x5f4, 0x4f8, 0xf54, 0xaaa, 0xddd}};
	eng::u16 m_hud_palette[4] {0x114u, 0xf84u, 0x735u, 0xffdu};
	Director m_dir {};
	eng::graphics::Animation m_anim {
		eng::Span<const eng::graphics::Frame> {kAnimFrames, 2u}, true};
	Pass m_pass {};
	eng::graphics::Visual m_visuals[4] {};
	scene::VisualId m_visual_ids[4] {};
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
	bool m_coin_taken[8] {};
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
