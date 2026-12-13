// Demo 207: capas vivas y animación de tiles sobre Beginning Fields.
//
// El bake base excluye las celdas animadas (Flowers/Water) y los objetos animados
// (Campfire). `cook-map.mjs` emite `animations.h` + banco planar + máscaras 1bpp;
// el runtime compone esas celdas y parchea solo los grupos cuyo frame cambia.
// La cámara recorre el mapa en una visita con paradas de 3 s para observar las
// tres animaciones; durante el desplazamiento no se parchean las capas vivas.
//
//   bash tools/build/build-demo.sh demos/techniques/amiga/playfield/207_tiled_live_layers_animation --debug --clean
//   bash tools/run/run-demo.sh demos/techniques/amiga/playfield/207_tiled_live_layers_animation

#include <eng/api/api.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/metrics.hpp>
#include <eng/debug/peripheral.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/run_status.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/level_presenter.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/graphics/map_sprite.hpp>
#include <eng/ui/map_cursor.hpp>
#include <eng/ui/keymap.hpp>
#include <eng/os/os.hpp>
#include <eng/platform/amiga/input_poll.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <proto/exec.h>
#include <exec/execbase.h>

#include "support/gcc8_c_support.h"

#include "../../../../../../out/assets/tiled/beginning-fields-live-flowers/selected/map_bundle.h"
#include "../../../../../../out/assets/tiled/beginning-fields-live-flowers/selected/tiled_map.h"
#include "../../../../../../out/assets/tiled/beginning-fields-live-flowers/selected/animations.h"

struct ExecBase* SysBase = nullptr;

#if defined(DEMO_DEBUG_ONE_CELL)
#ifndef DEMO_DEBUG_CELL
#if defined(DEMO_SEAM)
#define DEMO_DEBUG_CELL 116u
#define DEMO_DEBUG_CAM_X 48
#define DEMO_DEBUG_CAM_Y 144
#else
#define DEMO_DEBUG_CELL 5u
#define DEMO_DEBUG_CAM_X 0
#define DEMO_DEBUG_CAM_Y 0
#endif
#endif
#ifndef DEMO_DEBUG_CAM_X
#define DEMO_DEBUG_CAM_X 0
#endif
#ifndef DEMO_DEBUG_CAM_Y
#define DEMO_DEBUG_CAM_Y 0
#endif

constexpr eng::u16 kDebugCell = static_cast<eng::u16>(DEMO_DEBUG_CELL);
constexpr eng::s16 kDebugCamX = static_cast<eng::s16>(DEMO_DEBUG_CAM_X);
constexpr eng::s16 kDebugCamY = static_cast<eng::s16>(DEMO_DEBUG_CAM_Y);
constexpr eng::u16 kDebugAnimMaxJobs = 12u;
constexpr eng::u16 kDebugAnimMaxRows = 16u;

struct DebugAnimJob {
	eng::u32 dest;
	eng::u32 source;
	eng::u32 mask;
	eng::u32 checksum_before;
	eng::u32 checksum_source;
	eng::u32 checksum_mask;
	eng::u32 checksum_expected;
	eng::u32 checksum_after;
	eng::u16 words_per_row;
	eng::u16 height;
	eng::u16 dest_row_words;
	eng::u16 before[kDebugAnimMaxRows];
	eng::u8 kind;
	eng::u8 minterm;
	eng::u8 mismatch;
	eng::u8 pad;
};

struct DebugAnimBlit {
	eng::u32 magic;
	eng::u32 target_base;
	eng::u32 plane_stride;
	eng::u16 row_bytes;
	eng::u8 planes;
	eng::u8 job_count;
	eng::u8 mismatch_count;
	eng::u8 pending;
	eng::u16 cell;
	eng::s16 screen_x;
	eng::s16 ring_y;
	eng::s16 camx;
	eng::s16 camy;
	eng::s16 display_offset;
	DebugAnimJob jobs[kDebugAnimMaxJobs];
};
extern "C" {
__attribute__((used)) DebugAnimBlit g_debug_anim_blit {};
}
#endif

extern "C" {
__attribute__((used)) volatile eng::debug::RunStatus g_eng_run_status {
	eng::debug::run_status_magic,
	eng::debug::run_status_version,
	static_cast<eng::u16>(eng::debug::RunState::Cold),
	0,
	0,
};
#if defined(DEMO_BLIT_STATS)
__attribute__((used)) volatile eng::debug::FrameTelemetry g_eng_frame_telemetry { 0xffffffffu, 0u, 0u, 0u, 0u, { 0u, 0u, 0u } };
#endif
}

// Banco base interleaved (sin celdas animadas).
__asm__(".section tiles.MEMF_CHIP, \"aw\"\n"
	".globl g_tiled_bank\ng_tiled_bank:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-live-flowers/selected/tilebank.xlimited.bin\"\n"
	".globl g_tiled_bank_size\ng_tiled_bank_size:\n"
	".long . - g_tiled_bank");
extern "C" const unsigned char g_tiled_bank[];
extern "C" const unsigned int g_tiled_bank_size;

// Frames planares de `TILED_ANIM_TILE` (16×16 o 32×32) y máscaras 1bpp.
__asm__(".section anim_sheet.MEMF_CHIP, \"aw\"\n"
	".globl g_anim_sheet\ng_anim_sheet:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-live-flowers/selected/anim_sheet.bin\"\n"
	".globl g_anim_sheet_size\ng_anim_sheet_size:\n"
	".long . - g_anim_sheet");
extern "C" const unsigned char g_anim_sheet[];
extern "C" const unsigned int g_anim_sheet_size;

__asm__(".section anim_masks.MEMF_CHIP, \"aw\"\n"
	".globl g_anim_masks\ng_anim_masks:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-live-flowers/selected/anim_masks.bin\"\n"
	".globl g_anim_masks_size\ng_anim_masks_size:\n"
	".long . - g_anim_masks");
extern "C" const unsigned char g_anim_masks[];
extern "C" const unsigned int g_anim_masks_size;

namespace {
namespace playfield = eng::playfield;

#if defined(DEMO_PROF)
#define DEMO_PROF_INIT(n) ENG_PROF_INIT(n)
#define DEMO_PROF_FRAME() ENG_PROF_FRAME()
#define DEMO_PROF_BEGIN(s) ENG_PROF_BEGIN(s)
#define DEMO_PROF_END(s) ENG_PROF_END(s)
#else
#define DEMO_PROF_INIT(n) do { (void)sizeof(n); } while (0)
#define DEMO_PROF_FRAME() do {} while (0)
#define DEMO_PROF_BEGIN(s) do { (void)sizeof(s); } while (0)
#define DEMO_PROF_END(s) do { (void)sizeof(s); } while (0)
#endif

#if defined(DEMO_BLIT_STATS)
inline void stat_name(eng::u8 slot, const char* name) {
	eng::debug::DebugPeripheral::counter_name(
		slot, static_cast<eng::u32>(reinterpret_cast<eng::usize>(name)));
}
inline void stat_value(eng::u8 slot, eng::u32 value) {
	eng::debug::DebugPeripheral::counter_value(slot, value);
}
#define DEMO_STAT_NAME(slot, name) stat_name(slot, name)
#define DEMO_STAT_VALUE(slot, value) stat_value(slot, value)
#else
#define DEMO_STAT_NAME(slot, name) do { (void)sizeof(slot); } while (0)
#define DEMO_STAT_VALUE(slot, value) do { (void)sizeof(value); } while (0)
#endif



#ifndef TILED_MAP_TILE_W
#define TILED_MAP_TILE_W 16u
#endif
#ifndef TILED_MAP_TILE_H
#define TILED_MAP_TILE_H TILED_MAP_TILE_W
#endif
static_assert(TILED_MAP_TILE_W == TILED_MAP_TILE_H,
	      "la demo exige tiles cuadrados");
static_assert(TILED_ANIM_TILE == TILED_MAP_TILE_W,
	      "el frame animado debe usar el tamaño del mapa");
constexpr eng::u16 kTile = TILED_MAP_TILE_W;
constexpr eng::u16 kViewportW = 320u;
constexpr eng::u16 kViewportH = 256u; // total: 208 de campo + 48 de HUD
constexpr eng::u16 kFieldH = kViewportH - 48u;
constexpr eng::u16 kMapW = TILED_MAP_W * kTile;
constexpr eng::u16 kMapH = TILED_MAP_H * kTile;
constexpr eng::u16 kTourPauseSeconds = 3u;
#ifndef DEMO_TOUR_STEP
#define DEMO_TOUR_STEP 2
#endif
static_assert(DEMO_TOUR_STEP >= 1 && DEMO_TOUR_STEP <= 4,
	      "DEMO_TOUR_STEP debe estar en 1..4 (requisito de scroll de la demo)");
constexpr eng::s16 kTourStep = static_cast<eng::s16>(DEMO_TOUR_STEP); // px por eje y frame
constexpr eng::s32 kFirePreloadMargin = 32; // prepara el BOB antes de que asome
constexpr eng::s32 kDragMaxStep = 16; // arrastre manual: máximo px/eje por frame
constexpr eng::u8 kMaxTourStops = 8u;
constexpr eng::u8 kPlanes = TILED_MAP_PLANES;
constexpr eng::u16 kPaletteCount = (kPlanes == 6u) ? 32u : (1u << kPlanes);
constexpr eng::debug::Version kVersion {1u, 0u};
constexpr eng::u32 kReadyDetail = 0x20700000u;

// Corkscrew XY: anillo 288 (208 visibles + 2 filas de staging).
constexpr playfield::ScrollConsts kScrollConsts {
	kTile, kTile, 288u, 288u * kPlanes, kPlanes};

enum class Fail : eng::u32 {
	Memory = 0x00020701u,
	MapAsset = 0x00020705u,
	Animation = 0x00020706u,
	AnimationDraw = 0x00020716u,
	SceneBegin = 0x00020702u,
	Fill = 0x00020703u,
	ComposeInit = 0x00020704u,
	Scroll = 0x00020712u,
	Blitter = 0x00020710u,
	ComposeFrame = 0x00020711u,
	Presenter = 0x00020717u,
	HudFps = 0x00020718u, ///< el contador de fps del HUD no se actualizó
};

volatile eng::u32 g_work_cycles = 0u; // CPU real del frame, sin espera de VBlank
volatile eng::u32 g_work_max = 0u;    // peor frame medido (presupuesto real)
eng::u16 g_palette[32] {};
eng::u16 g_hud_palette[16] {};

void build_palette(const eng::Level& level) {
	const eng::Level::AssetView& map = level.asset();
	const eng::u16 count = map.palette_count() < kPaletteCount ? map.palette_count() : kPaletteCount;
	for (eng::u16 i = 0u; i < count; ++i) g_palette[i] = map.palette_word(i);
}

struct DemoGame {
	eng::Level m_level {};
	eng::Level::LayerView m_layer {};
	eng::TiledAnimator animator {};
	eng::TiledLayerBinding m_layer_bindings[eng::kTiledAnimationMaxLayers] {};
	eng::u8 m_layer_binding_count = 0u;

	using Scene = playfield::XlimitedScene<kScrollConsts, eng::Level::LayerView>;
	using Presenter = playfield::LevelPresenter<kScrollConsts, eng::amiga::AmigaBackend>;
	struct FramePass final : playfield::LevelFramePass<Scene> {
		DemoGame* game = nullptr;
		explicit FramePass(DemoGame& owner) noexcept : game(&owner) {}
		bool draw_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&) override;
		bool after_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&,
				  eng::Span<const eng::graphics::DirtyRect>) override;
	};

	Scene scene {};
	playfield::XlimitedSceneConfigT<eng::Level::LayerView> scene_cfg {};
	Presenter presenter {m_level, scene};
	FramePass frame_pass {*this};
	eng::graphics::FramePlan plan {};
	eng::debug::HostHud host_hud {};
	eng::playfield::TilePatchStats m_patch_stats {};      // acumulado para ENG_METRICS
	eng::playfield::TilePatchStats m_last_patch_stats {}; // último frame para el HUD J/B0..B2
	eng::u16 m_patch_attempts = 0u;
	eng::u16 m_patch_jobs = 0u;

	// Save-under por celda viva (fondo real bajo cada overlay). Vive en la
	// escena/demo, no en el playfield; 96 cubre el máximo visible de la visita.
	// Dos arenas: 96 × 192 B = 18 KB para celdas de tile y 8 × 1,5 KB = 12 KB
	// para sprites fusionados de hasta 8 celdas.
	eng::graphics::MapCellSaveCacheSet<96u, 8u> m_cell_save {};
	// La fogata se pinta como BOB opaco durante el scroll: cada frame se
	// precompone una vez con el fondo estático de su celda y se copia con un
	// solo blit, sin restore/recaptura por frame.
	eng::Block<eng::BobTag, eng::MemoryKind::Chip> m_fire_frames {};
	eng::graphics::Sprite m_fire_sprite {};
	eng::graphics::MapSprite m_fire_map {};
	eng::Ref<eng::amiga::AmigaBackend> m_backend {};
	bool m_fire_ready = false;
	bool m_fire_on_screen = false; ///< el BOB de la fogata está en la ventana actual
	eng::u16 m_fire_group = 0xffffu;
	eng::u16 m_fire_cell_x = 0u;
	eng::u16 m_fire_cell_y = 0u;
	eng::u16 m_fire_w = 0u;
	eng::u16 m_fire_h = 0u;
	eng::TiledAnimatedObject m_objects[4] {};
	eng::u16 m_object_count = 0u;
	eng::ui::MapCursor m_cursor {};
	eng::amiga::MousePollState m_mouse_poll {};
	eng::s16 m_cursor_x = 160;
	eng::s16 m_cursor_y = 128;
	eng::s16 m_msg_cursor_x = 160;
	eng::s16 m_msg_cursor_y = 128;
	bool m_msg_cursor_valid = false;
	eng::s16 m_drag_cursor_x = 0;
	eng::s16 m_drag_cursor_y = 0;
	eng::s32 m_drag_camera_x = 0;
	eng::s32 m_drag_camera_y = 0;
	eng::u16 m_key_events = 0u;
	eng::u16 m_mouse_events = 0u;
	eng::u16 m_last_key = 0u;
	eng::s16 m_last_mouse_dx = 0;
	eng::s16 m_last_mouse_dy = 0;
	eng::u8 m_last_mouse_buttons = 0u;
	bool m_dragging = false;
	bool m_manual_control = false;
	bool m_drag_panned = false; ///< el cursor movió la cámara en este frame
	struct CameraStop {
		eng::s16 x = 0;
		eng::s16 y = 0;
		eng::u8 layer = 0xffu;
	};
	CameraStop m_stops[kMaxTourStops] {};
	eng::u8 m_stop_count = 0u;
	eng::u8 m_stop_index = 0u;
	eng::u16 m_pause_frames = 0u;
	eng::s32 m_camera_x = 0;
	eng::s32 m_camera_y = 0;
	bool ready = false;
	bool m_compose_dirty = true;
	eng::u32 m_update_start = 0u;
	eng::u32 m_update_cycles = 0u;
	eng::u32 m_render_start = 0u;
	eng::u32 m_render_cycles = 0u;
	eng::u8 m_pause_warmup = 0u;
	bool m_hud_pending = false;
	bool m_patch_busy = false;
	eng::u8 m_hud_busy_frames = 0u; // frames seguidos con parche pendiente (tope de refresco del HUD)
	eng::u16 m_hud_anim_group = 0u; // grupo que muestra el HUD en A= (fogata fusionada si existe)
	eng::u32 m_frame_index = 0u; ///< frame que ve el pase (tick de animación y cadencia del parche).
	bool m_tour_paused = false; ///< cámara detenida en una parada.
	bool m_patch_active = false; ///< el parche puede ejecutarse (parada y sin arrastre).
	bool m_pass_failed = false; ///< el pase no pudo encolar el parche.

	static constexpr eng::s16 wrap_camera(eng::s32 value, eng::s32 span) {
		value %= span;
		if (value < 0) value += span;
		return static_cast<eng::s16>(value);
	}

	/// Cámara centrada en el cluster visible más denso de una capa viva. El
	/// bounding box global puede caer en una zona vacía (el agua se reparte en
	/// varios clusters), así que se elige la celda que ve más celdas de su capa
	/// dentro de una ventana del tamaño del viewport. Es genérico para cualquier
	/// mapa: solo usa las celdas y el wrap declarados por el animador.
	bool camera_for_layer(eng::u8 layer, eng::s16& x, eng::s16& y) const {
		const eng::TiledAnimationLayer& view = animator.layer(layer);
		const eng::s32 wrap_w = view.wrap_x != 0u
			? static_cast<eng::s32>(view.wrap_x) : static_cast<eng::s32>(view.width);
		const eng::s32 wrap_h = view.wrap_y != 0u
			? static_cast<eng::s32>(view.wrap_y) : static_cast<eng::s32>(view.height);
		if (wrap_w <= 0 || wrap_h <= 0) return false;
		const eng::s32 half_w = static_cast<eng::s32>(kViewportW / kTile) / 2;
		const eng::s32 half_h = static_cast<eng::s32>(kFieldH / kTile) / 2;
		eng::u16 best_score = 0u;
		eng::s32 best_x = 0, best_y = 0;
		for (eng::u16 i = 0u; i < animator.cell_count(); ++i) {
			const eng::TiledAnimationCell& center = animator.cell(i);
			if (center.layer != layer) continue;
			eng::u16 score = 0u;
			for (eng::u16 j = 0u; j < animator.cell_count(); ++j) {
				const eng::TiledAnimationCell& cell = animator.cell(j);
				if (cell.layer != layer) continue;
				eng::s32 dx = static_cast<eng::s32>(cell.x) - static_cast<eng::s32>(center.x);
				eng::s32 dy = static_cast<eng::s32>(cell.y) - static_cast<eng::s32>(center.y);
				if (dx < 0) dx = -dx;
				if (dy < 0) dy = -dy;
				if (view.wrap_x != 0u && dx > wrap_w / 2) dx = wrap_w - dx;
				if (view.wrap_y != 0u && dy > wrap_h / 2) dy = wrap_h - dy;
				if (dx <= half_w && dy <= half_h) ++score;
			}
			if (score > best_score ||
			    (score == best_score && center.x < best_x) ||
			    (score == best_score && center.x == best_x &&
			     center.y < best_y)) {
				best_score = score;
				best_x = static_cast<eng::s32>(center.x);
				best_y = static_cast<eng::s32>(center.y);
			}
		}
		if (best_score == 0u) return false;
		const eng::s32 center_x = best_x * static_cast<eng::s32>(kTile) +
					 static_cast<eng::s32>(kTile) / 2;
		const eng::s32 center_y = best_y * static_cast<eng::s32>(kTile) +
					 static_cast<eng::s32>(kTile) / 2;
		const eng::s32 max_x = static_cast<eng::s32>(kMapW) - static_cast<eng::s32>(kViewportW);
		const eng::s32 max_y = static_cast<eng::s32>(kMapH) - static_cast<eng::s32>(kFieldH);
		eng::s32 cam_x = center_x - static_cast<eng::s32>(kViewportW) / 2;
		eng::s32 cam_y = center_y - static_cast<eng::s32>(kFieldH) / 2;
		if (cam_x < 0) cam_x = 0;
		if (cam_x > max_x) cam_x = max_x;
		if (cam_y < 0) cam_y = 0;
		if (cam_y > max_y) cam_y = max_y;
		x = static_cast<eng::s16>(cam_x);
		y = static_cast<eng::s16>(cam_y);
		return true;
	}

	eng::u16 pause_frames() const {
		// La pausa se mide en frames de la cadencia observada; si el HUD aún no
		// tiene una ventana válida, usar 34 fps (la cadencia típica de la visita).
		const eng::u32 fps10 = host_hud.fps10();
		const eng::u32 fps = fps10 >= 250u ? fps10 / 10u : 34u;
		return static_cast<eng::u16>(fps * kTourPauseSeconds);
	}

	void add_stop(eng::s16 x, eng::s16 y, eng::u8 layer = 0xffu) {
		if (m_stop_count >= kMaxTourStops) return;
		for (eng::u8 i = 0u; i < m_stop_count; ++i) {
			if (m_stops[i].x == x && m_stops[i].y == y && m_stops[i].layer == layer) return;
		}
		m_stops[m_stop_count++] = CameraStop {x, y, layer};
	}

	[[nodiscard]] static constexpr bool is_cover_layer(eng::u8 layer) noexcept {
#if defined(TILED_ANIM_COVER_LAYER) && (TILED_ANIM_COVER_LAYER != 0xffffu)
		return layer == static_cast<eng::u8>(TILED_ANIM_COVER_LAYER);
#else
		(void)layer;
		return false;
#endif
	}

	/// Paradas derivadas del mapa: cada capa viva, esquinas y centro. La cámara
	/// recorre todo el lienzo en una vuelta y vuelve a la primera parada.
	void build_tour() {
		m_stop_count = 0u;
		eng::s16 x = 0, y = 0;
#if defined(DEMO_DEBUG_ONE_CELL)
		add_stop(kDebugCamX, kDebugCamY); // diagnóstico: una sola celda visible
#endif
		for (eng::u8 layer = 0u; layer < animator.layer_count(); ++layer) {
			if (is_cover_layer(layer)) continue;
			if (camera_for_layer(layer, x, y)) add_stop(x, y, layer);
		}
		add_stop(0, 0);
		add_stop(static_cast<eng::s16>(kMapW - kViewportW), 0);
		add_stop(static_cast<eng::s16>(kMapW - kViewportW), static_cast<eng::s16>(kMapH - kFieldH));
		add_stop(0, static_cast<eng::s16>(kMapH - kFieldH));
		add_stop(static_cast<eng::s16>(kMapW / 2u), static_cast<eng::s16>(kMapH / 2u));
		if (m_stop_count == 0u) add_stop(0, 0);
		m_stop_index = m_stop_count > 1u ? 1u : 0u;
		m_camera_x = m_stops[0].x;
		m_camera_y = m_stops[0].y;
		m_pause_frames = pause_frames();
	}

	/// Avance de la vuelta: pausa 3 s en cada parada y después mueve la cámara
	/// hacia la siguiente a paso fijo. Devuelve el delta que consume `scene.update`.
	void update_tour(eng::s16& dx, eng::s16& dy) {
		dx = 0;
		dy = 0;
		if (m_pause_frames != 0u) {
			--m_pause_frames;
			return;
		}
		const CameraStop& target = m_stops[m_stop_index];
		const eng::s32 tx = target.x - m_camera_x;
		const eng::s32 ty = target.y - m_camera_y;
		dx = static_cast<eng::s16>(tx > kTourStep ? kTourStep : tx < -kTourStep ? -kTourStep : tx);
		dy = static_cast<eng::s16>(ty > kTourStep ? kTourStep : ty < -kTourStep ? -kTourStep : ty);
		m_camera_x += dx;
		m_camera_y += dy;
		if (m_camera_x == target.x && m_camera_y == target.y) {
			m_pause_frames = pause_frames();
			m_pause_warmup = 2u;
			m_stop_index = static_cast<eng::u8>((m_stop_index + 1u) % m_stop_count);
		}
	}

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
#if defined(DEMO_DEBUG_ONE_CELL)
		g_debug_anim_blit.magic = 0x414E494Du;
#endif
		DEMO_PROF_INIT(8u);
		DEMO_STAT_NAME(0u, "jobs");
		DEMO_STAT_NAME(1u, "words");
		DEMO_STAT_NAME(2u, "masked");
		DEMO_STAT_NAME(3u, "copy");
		DEMO_STAT_NAME(4u, "groups");
		DEMO_STAT_NAME(5u, "tick");
		eng::debug::mark_init_started(g_eng_run_status);
		m_backend = eng::Ref<eng::amiga::AmigaBackend> {backend};
		// Pool de chip: bitmap corkscrew + HUD + Copper + save-under de celdas
		// vivas (96 × 16×16 × 6 planos = 18 KB). 16K slow para el resto.
		// La variante DEMO_DOUBLE_BUFFER reserva 256K para el segundo ring.
#if defined(DEMO_DOUBLE_BUFFER)
		constexpr eng::u32 kChipBytes = 256u * 1024u;
#else
		// 128K chip: anillo 69K + HUD 11,5K + save-under 30K (arena pequeña
		// 96×192 B + arena grande 8×1,5 KB) + frames precompuestos del BOB de
		// la fogata (9 KB). Con 104K la reserva del save-under fallaba.
		constexpr eng::u32 kChipBytes = 128u * 1024u;
#endif
		if (!backend.configure_memory({kChipBytes, 16u * 1024u, 0u})) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Memory);
			return;
		}
		if (!m_level.open({kMapBundle, sizeof(kMapBundle)})) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		if (m_level.asset().planes() != kPlanes || !m_level.asset().palette_count()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		m_layer = m_level.base();
		build_palette(m_level);

		// Las tablas de grupos/capas/celdas viven en el chunk EANM del bundle;
		// el animador las decodifica y copia a su almacenamiento fijo. Los frames
		// y máscaras siguen siendo bancos Chip externos (DMA).
		if (!m_level.configure_animator(
			    animator,
			    eng::as_chip(eng::Pattern {g_anim_sheet, TILED_ANIM_SHEET_BYTES}),
			    eng::as_chip(eng::MaskBytes {g_anim_masks, TILED_ANIM_MASK_BYTES})) ||
		    !animator.configured() || g_anim_sheet_size != TILED_ANIM_SHEET_BYTES ||
		    g_anim_masks_size != TILED_ANIM_MASK_BYTES ||
		    animator.group_count() != TILED_ANIM_GROUP_COUNT) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Animation);
			return;
		}
		animator.set_tick(0u);
#if defined(DEMO_NO_LIVE)
		// Ablación: deja solo la base cocida (sin overlays vivos ni coberturas)
		// para separar un defecto del bake de uno del parche.
		for (eng::u8 layer = 0u; layer < animator.layer_count(); ++layer) {
			animator.set_layer_animation_enabled(layer, false);
		}
#endif
		// La fogata va como BOB (save-under propio): se excluye del parche de
		// tiles y se localiza el grupo fusionado 32x32 de la capa 2.
		if (!setup_fire_bob(backend)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Animation);
			return;
		}
#if defined(DEMO_NO_LIVE)
		m_fire_group = 0xffffu;
#endif
		if (fire_layer() < animator.layer_count()) {
			animator.set_layer_animation_enabled(fire_layer(), false);
		}

#if defined(DEMO_DEBUG_ONE_CELL)
		animator.set_test_cell(kDebugCell);
#endif
		build_tour();
#if defined(DEMO_FIRE_PROBE)
		// Sonda: centra la cámara en el BOB fusionado del fuego y detiene la
		// visita para verificar que su animación lazy entra en pantalla.
		if (m_fire_group != 0xffffu) {
			eng::s32 fire_cam_x = static_cast<eng::s32>(m_fire_cell_x) * kTile +
					      static_cast<eng::s32>(m_fire_w) / 2 -
					      static_cast<eng::s32>(kViewportW) / 2;
			eng::s32 fire_cam_y = static_cast<eng::s32>(m_fire_cell_y) * kTile +
					      static_cast<eng::s32>(m_fire_h) / 2 -
					      static_cast<eng::s32>(kFieldH) / 2;
			const eng::s32 max_x = static_cast<eng::s32>(kMapW) - kViewportW;
			const eng::s32 max_y = static_cast<eng::s32>(kMapH) - kFieldH;
			if (fire_cam_x < 0) fire_cam_x = 0;
			if (fire_cam_y < 0) fire_cam_y = 0;
			if (fire_cam_x > max_x) fire_cam_x = max_x;
			if (fire_cam_y > max_y) fire_cam_y = max_y;
			m_camera_x = static_cast<eng::s16>(fire_cam_x);
			m_camera_y = static_cast<eng::s16>(fire_cam_y);
			m_fire_on_screen = true;
			m_pause_frames = 0xffffu;
			m_pause_warmup = 2u;
		}
#endif
#if defined(DEMO_FIRE_EDGE_PROBE)
		// Sonda de borde: deja visible solo la franja izquierda de la fogata
		// para comprobar que entra parcialmente y no aparece de golpe.
		if (m_fire_group != 0xffffu) {
			m_camera_x = wrap_camera(
				static_cast<eng::s32>(m_fire_cell_x) * kTile -
				static_cast<eng::s32>(kViewportW) + 10,
				kMapW);
			m_camera_y = wrap_camera(
				static_cast<eng::s32>(m_fire_cell_y) * kTile +
				static_cast<eng::s32>(m_fire_h) / 2 -
				static_cast<eng::s32>(kFieldH) / 2,
				kMapH);
			m_fire_on_screen = true;
			m_pause_frames = 0xffffu;
			m_pause_warmup = 2u;
		}
#endif
#if defined(DEMO_FLOWER_QUADRANT)
		// Auditoría visual de las 61 flores: rejilla 3×4 de cámaras fijas.
		static_assert(DEMO_FLOWER_QUADRANT >= 0 && DEMO_FLOWER_QUADRANT < 12,
			      "DEMO_FLOWER_QUADRANT debe estar en 0..11");
		m_camera_x = static_cast<eng::s32>(DEMO_FLOWER_QUADRANT % 3) * 160;
		m_camera_y = static_cast<eng::s32>(DEMO_FLOWER_QUADRANT / 3) * 144;
		m_pause_frames = 0xffffu;
		m_pause_warmup = 2u;
#endif
#if defined(DEMO_SCROLL_NOW)
		m_pause_frames = 0u; // diagnóstico: medir solo el tramo de scroll
#endif
#if defined(DEMO_DEBUG_ONE_CELL)
		m_stop_index = 0u;
		m_camera_x = m_stops[0].x;
		m_camera_y = m_stops[0].y;
		m_pause_frames = 0xffffu; // congelar cámara para la celda única
#endif
#if defined(DEMO_TOUR_STOP)
		// Diagnóstico: congelar la visita en una parada concreta (0=flores,
		// 1=agua, 2=fogata, 3..=esquinas/centro) para capturar su animación.
		constexpr eng::u8 kTourStop = static_cast<eng::u8>(DEMO_TOUR_STOP);
		m_stop_index = kTourStop < m_stop_count
			? static_cast<eng::u8>((kTourStop + 1u) % m_stop_count) : 0u;
		m_camera_x = m_stops[kTourStop < m_stop_count ? kTourStop : 0u].x;
		m_camera_y = m_stops[kTourStop < m_stop_count ? kTourStop : 0u].y;
		m_pause_frames = 0xffffu;
		m_pause_warmup = 2u;
#endif
#if defined(DEMO_COVER_PROBE)
		for (eng::u16 i = 0u; i < animator.cell_count(); ++i) {
			const eng::TiledAnimationCell& cell = animator.cell(i);
			if (!is_cover_layer(cell.layer)) continue;
			m_camera_x = wrap_camera(
				static_cast<eng::s32>(cell.x) * kTile + kTile / 2 -
				static_cast<eng::s32>(kViewportW) / 2, kMapW);
			m_camera_y = wrap_camera(
				static_cast<eng::s32>(cell.y) * kTile + kTile / 2 -
				static_cast<eng::s32>(kFieldH) / 2, kMapH);
			m_pause_frames = 0xffffu;
			m_pause_warmup = 2u;
			break;
		}
#endif
		m_level.bind_animator(animator);
		m_layer_binding_count = 0u;
		const eng::u8 layer_count = static_cast<eng::u8>(animator.layer_count());
		const eng::u8 cover_layer =
#if defined(TILED_ANIM_COVER_LAYER) && (TILED_ANIM_COVER_LAYER != 0xffffu)
			static_cast<eng::u8>(TILED_ANIM_COVER_LAYER);
#else
			0xffu;
#endif
		for (eng::u8 layer = 0u; layer < layer_count; ++layer) {
			if (layer == cover_layer) continue;
			const auto priority = (layer == 0u)
				? eng::TiledAnimationPriority::Background
				: ((layer + 1u == layer_count)
					? eng::TiledAnimationPriority::Foreground
					: eng::TiledAnimationPriority::Decor);
			m_layer_bindings[m_layer_binding_count++] = eng::TiledLayerBinding {
				layer, eng::TiledLayerMode::AnimatedOverlay, false,
				static_cast<eng::u8>(priority)};
		}
		m_level.configure_layers(eng::Span<const eng::TiledLayerBinding> {
			m_layer_bindings, m_layer_binding_count});

		scene_cfg.viewport_w = kViewportW;
		scene_cfg.viewport_h = kViewportH;
		scene_cfg.hud.height = 48u;
		scene_cfg.hud.planes = 4u;
		scene_cfg.hud.palette = g_hud_palette;
		scene_cfg.tile_width = kTile;
		scene_cfg.tile_height = kTile;
		scene_cfg.planes = m_level.asset().planes();
		scene_cfg.fetch_mode = 0u;
		scene_cfg.y_mode = playfield::AxisPolicy::Ring;
		scene_cfg.direction = playfield::DirectionPolicy::Bidirectional;
		scene_cfg.display_height = 288u;
		scene_cfg.max_step = 16u;
		scene_cfg.map = m_layer;
		scene_cfg.tileset_count = m_level.asset().tile_count();
		scene_cfg.blocks_prebuilt = g_tiled_bank;
		scene_cfg.blocks_prebuilt_size = g_tiled_bank_size;
		scene_cfg.palette = g_palette;
#if !defined(DEMO_NO_CURSOR)
		scene_cfg.sprite_data_bytes = eng::ui::MapCursor::kDataBytes;
		scene_cfg.sprites_armed = true;
#endif
		scene_cfg.animator = animator; // referencia no propietaria al animador de la demo
#if defined(TILED_ANIM_COVER_LAYER) && (TILED_ANIM_COVER_LAYER != 0xffffu) && !defined(DEMO_NO_COVER)
		// Objetos estáticos que van encima de una celda viva: el parche los
		// reestampa tras pintar la celda (la banca junto a la fogata).
		// `DEMO_NO_COVER=1` es la ablación para medir su coste.
		scene_cfg.cover_layer = static_cast<eng::u8>(TILED_ANIM_COVER_LAYER);
#endif
#if defined(DEMO_DOUBLE_BUFFER)
		scene_cfg.double_buffer = true;
#endif

		if (!scene.begin(backend.memory_manager(), scene_cfg)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::SceneBegin);
			return;
		}
#if !defined(DEMO_NO_CURSOR)
		if (!m_cursor.bind(scene.sprites(), scene.sprite_data_view(), scene.sprites().sprite_words())) {
			eng::debug::mark_failed(g_eng_run_status, Fail::SceneBegin);
			return;
		}
		m_cursor.move(160, 128);
#endif
		if (!scene.fill(backend, plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Fill);
			return;
		}
		// La visita arranca centrada en la fogata; las capas vivas siguen
		// visibles mientras la cámara recorre el mapa.
		if (!scene.pre_scroll(backend, plan, m_camera_x, m_camera_y)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Scroll);
			return;
		}
		// Dos arenas de save-under: celda = tile × tile × planos (192 B con
		// 16×16×6) y sprite fusionado = hasta 8 celdas (1,5 KB). Reservar por celda
		// fragmenta el BlockPool (64 huecos).
		const eng::u32 cell_bytes = static_cast<eng::u32>(animator.tile()) *
					    animator.tile() * animator.plane_count() / 8u; // 192 B (16×16×6)
		m_cell_save.configure(backend.memory_manager().chip(), cell_bytes,
				      cell_bytes * 8u); // 8 celdas = hasta 2×4 tiles por sprite grande
		if (!m_level.present_live_layers(backend, scene, plan, m_cell_save)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::AnimationDraw);
			return;
		}
		animator.clear_changes();
		// La fogata es un BOB opaco precompuesto: se pinta sobre la base ya
		// compuesta, no la incluye `present_live_layers`.
		if (!prepare_fire_frames(backend)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Animation);
			return;
		}
		plan.clear();
		if (!draw_fire(plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::AnimationDraw);
			return;
		}
		if (plan.blit_job_count() != 0u && !backend.execute_frame_plan(plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Blitter);
			return;
		}
#if defined(DEMO_DOUBLE_BUFFER)
		// El fill/pre_scroll y el pase inicial de animaciones se hicieron en el
		// ring de render; volcar el frame completo al display antes de presentar.
		if (!scene.replicate_full_to_display(backend)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Blitter);
			return;
		}
		scene.flip();
		m_compose_dirty = true;
#endif
		if (!scene.compose()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ComposeInit);
			return;
		}
		m_compose_dirty = false;
		scene.takeover(backend);
		presenter.set_frame_pass(frame_pass);
		presenter.track_camera(&m_camera_x, &m_camera_y);
		// El parche y el scroll los conduce el presenter; la Copperlist solo se
		// recompone cuando la cámara cambia o tras un flip.
		presenter.set_compose_each_frame(false);
		ready = true;
		host_hud.seed(0u, eng::debug::prof_clock());
		eng::debug::mark_ready(g_eng_run_status, kReadyDetail);
	}

	/// Tope de jobs del parche por frame para una capa densa (agua: 155 celdas).
	/// Con 2 se mantiene el presupuesto de un campo a 50 Hz; el resto de grupos
	/// queda diferido y el cursor round-robin los recupera en frames posteriores.
	static constexpr eng::u16 kPausePatchJobs = 2u;

	/// Capa protagonista de la parada actual. El presupuesto de un solo campo
	/// no permite animar a la vez todas las capas del mapa; cada parada anima la
	/// capa que le corresponde y la visita cubre todas las capas vivas.
	[[nodiscard]] eng::u8 focused_layer() const noexcept {
		if (m_stop_count == 0u) return 0xffu;
		const eng::u8 current = static_cast<eng::u8>(
			(m_stop_index + m_stop_count - 1u) % m_stop_count);
		return m_stops[current].layer;
	}

	[[nodiscard]] eng::u8 fire_layer() const noexcept {
		return m_fire_group == 0xffffu ? 0xffu : animator.group_layer(m_fire_group);
	}

	/// Celdas del bake que pertenecen a la capa protagonista. Se usa para elegir
	/// un presupuesto de parche conservador cuando la capa tiene muchas celdas.
	[[nodiscard]] eng::u16 focused_cell_count() const noexcept {
		const eng::u8 focus = focused_layer();
		eng::u16 count = 0u;
		for (eng::u16 i = 0u; i < animator.cell_count(); ++i) {
			if (animator.cell(i).layer == focus) ++count;
		}
		return count;
	}

	/// Política de presupuesto: durante el scroll no se parchea el bitmap (el
	/// desplazamiento queda fluido y sin carrera con el haz); en una parada se
	/// anima la capa protagonista. El parche durante scroll medía 43-47 fps con
	/// picos de dos campos, por eso se excluye del camino caliente.
	void apply_animation_budget(bool paused) {
#if defined(DEMO_NO_LIVE)
		(void)paused;
		return;
#else
		for (eng::u8 layer = 0u; layer < animator.layer_count(); ++layer) {
			animator.set_layer_animation_enabled(layer, false);
		}
		if (paused) {
			for (eng::u8 layer = 0u; layer < animator.layer_count(); ++layer) {
				// La capa de cobertura no se anima, pero debe seguir habilitada:
				// draw_cell_cover la reestampa después de cada frame del tile que tapa.
				const bool live = is_cover_layer(layer) ||
					(layer != fire_layer());
				animator.set_layer_animation_enabled(layer, live);
			}
		}
#if defined(DEMO_DISABLE_LAYER)
		animator.set_layer_animation_enabled(DEMO_DISABLE_LAYER, false);
#endif
#endif
	}

	/// Localiza el primer grupo mayor que un tile (objeto fusionado en el bake)
	/// y prepara su BOB. No depende de una capa ni de un índice concretos.
	bool setup_fire_bob(eng::amiga::AmigaBackend& backend) {
		// Detección genérica de objetos fusionados del bake. Cualquier grupo con
		// ancho/alto mayor que el tile entra por el mismo contrato que la fogata;
		// no se busca un índice, un nombre ni un tamaño concreto.
		m_object_count = eng::collect_tiled_objects<4>(
			animator.groups(), animator.cells(), animator.tile(),
			{ m_objects, 4u });
		if (m_object_count == 0u) return true;
		const eng::TiledAnimatedObject& object = m_objects[0];
		m_fire_group = object.group;
		const eng::TiledAnimationGroup& grp = animator.group(m_fire_group);
		if (grp.first_cell >= animator.cell_count()) return false;
		const eng::TiledAnimationCell& cell = animator.cell(grp.first_cell);
		m_fire_cell_x = cell.x;
		m_fire_cell_y = cell.y;
		m_fire_w = animator.group_pixel_width(m_fire_group);
		m_fire_h = animator.group_pixel_height(m_fire_group);
		if (m_fire_w < 16u || (m_fire_w & 15u) != 0u || m_fire_h == 0u) return false;
		m_hud_anim_group = m_fire_group;
		// Reservar antes de que la escena fragmente el pool Chip.
		const eng::u16 pre_words = static_cast<eng::u16>(m_fire_w / 16u + 1u);
		const eng::u16 pre_row_bytes = static_cast<eng::u16>(pre_words * 2u);
		const eng::u32 frame_bytes = static_cast<eng::u32>(pre_row_bytes) *
					     m_fire_h * animator.plane_count();
		m_fire_frames = backend.memory_manager().chip().reserve<eng::BobTag>(
			frame_bytes * grp.frame_count, 16u);
		return m_fire_frames.valid();
	}

	/// Resuelve la posición del BOB de la fogata en el anillo actual.
	[[nodiscard]] bool fire_target(eng::u16& target_x, eng::u16& ring_y,
				       eng::s32 margin = 0) const noexcept {
		const eng::s32 wx = static_cast<eng::s32>(m_fire_cell_x) * kTile;
		const eng::s32 wy = static_cast<eng::s32>(m_fire_cell_y) * kTile;
		eng::s32 camx = scene.bg().mapposx() % kMapW;
		if (camx < 0) camx += kMapW;
		eng::s32 camy = scene.bg().mapposy() % kMapH;
		if (camy < 0) camy += kMapH;
		eng::s32 sx = wx - camx;
		if (sx < 0) sx += kMapW;
		// Solape parcial: la fogata entra/sale por el borde sin aparecer de golpe
		// cuando el rectángulo completo cabe en la ventana.
		if (sx >= static_cast<eng::s32>(kViewportW) + margin ||
		    sx + static_cast<eng::s32>(m_fire_w) <= 0) return false;
		eng::s32 sy = wy - camy - static_cast<eng::s32>(kTile);
		if (sy < 0) sy += kMapH;
		if (sy >= static_cast<eng::s32>(kFieldH) + margin ||
		    sy + static_cast<eng::s32>(m_fire_h) <= 0) return false;
		const eng::s32 dh = static_cast<eng::s32>(scene.bg().display_height());
		eng::s32 ry = static_cast<eng::s32>(scene.bg().display_offset()) + sy;
		if (ry >= dh) ry -= dh;
		target_x = static_cast<eng::u16>(wx);
		ring_y = static_cast<eng::u16>(ry);
		return true;
	}

	/// Precompone cada frame de la fogata sobre el fondo estático de su celda.
	/// El resultado es un BOB opaco: en runtime solo se copia, sin restore ni
	/// recaptura, y el scroll mueve sus píxeles junto con el anillo.
	bool prepare_fire_frames(eng::amiga::AmigaBackend& backend) {
		m_fire_ready = false;
		if (m_fire_group == 0xffffu) return true;
		const eng::TiledAnimationGroup& grp = animator.group(m_fire_group);
		if (grp.frame_stride == 0u || grp.mask_stride == 0u ||
		    (grp.flags & playfield::kTileAnimationFlagInterleaved) != 0u ||
		    grp.frame_count == 0u) {
			return false;
		}
		eng::u16 tx = 0u, ry = 0u;
		if (!fire_target(tx, ry, kFirePreloadMargin)) {
			// La fogata aún no está en la ventana (ni en el margen de
			// preload): se preparará cuando asome, antes de ser visible.
			return true;
		}
		const auto context = scene.sprite_context();
		const auto& target = context.targets[0];
		const eng::u16 planes = animator.plane_count();
		const eng::u16 source_row_bytes = static_cast<eng::u16>((m_fire_w / 16u) * 2u);
		const eng::u32 source_plane_stride = static_cast<eng::u32>(source_row_bytes) * m_fire_h;
		const eng::u16 pre_words = static_cast<eng::u16>(m_fire_w / 16u + 1u);
		const eng::u16 pre_row_bytes = static_cast<eng::u16>(pre_words * 2u);
		const eng::u32 frame_bytes =
			static_cast<eng::u32>(pre_row_bytes) * m_fire_h * planes;
		const eng::u32 total = frame_bytes * grp.frame_count;
		if (!m_fire_frames.valid() || m_fire_frames.size() < total) return false;
		const auto out = m_fire_frames.view;
		for (eng::u32 i = 0u; i < total; ++i) out[i] = 0u;
		const eng::u32 target_row = target.bitmap_row_bytes();
		const eng::u32 source_row = grp.sheet_offset;
		const eng::u32 mask_row = grp.mask_offset;
		for (eng::u8 f = 0u; f < grp.frame_count; ++f) {
			const eng::u32 frame_base = source_row + eng::u32(f) * grp.frame_stride;
			const eng::u32 mask_base = mask_row + eng::u32(f) * grp.mask_stride;
			const eng::u32 out_base = eng::u32(f) * frame_bytes;
			for (eng::u16 p = 0u; p < planes; ++p) {
				const eng::u8* plane = target.plane_address(p).ptr();
				const eng::u8* source = g_anim_sheet + frame_base +
							static_cast<eng::u32>(p) * source_plane_stride;
				const eng::u8* mask = g_anim_masks + mask_base;
				for (eng::u16 y = 0u; y < m_fire_h; ++y) {
					const eng::u8* bg_row = plane +
						eng::u32((ry + y) % target.height) * target_row;
					const eng::u8* src_row = source + eng::u32(y) * source_row_bytes;
					const eng::u8* mask_src = mask + eng::u32(y) * source_row_bytes;
					for (eng::u16 x = 0u; x < m_fire_w; ++x) {
						const eng::u32 sx = (eng::u32(tx) + x) % target.width;
						const bool bg = ((bg_row[sx >> 3u] >> (7u - (sx & 7u))) & 1u) != 0u;
						const bool m = ((mask_src[x >> 3u] >> (7u - (x & 7u))) & 1u) != 0u;
						const bool s = ((src_row[x >> 3u] >> (7u - (x & 7u))) & 1u) != 0u;
						if (!(m ? s : bg)) continue;
						const eng::u32 at = out_base +
								    (eng::u32(y) * planes + p) * pre_row_bytes +
								    (x >> 3u);
						out[at] = static_cast<eng::u8>(out[at] | (0x80u >> (x & 7u)));
					}
				}
			}
		}
		eng::graphics::Bob bob {};
		bob.sheet = m_fire_frames.mem_view();
		bob.width = m_fire_w;
		bob.height = m_fire_h;
		bob.planes = static_cast<eng::u8>(planes);
		bob.frame_count = grp.frame_count;
		bob.frame_stride = frame_bytes;
		bob.layout = eng::graphics::BobLayout::Interleaved;
		bob.draw = eng::graphics::BobDraw::Opaque;
		bob.sheet_row_bytes = pre_row_bytes;
		m_fire_sprite = eng::graphics::Sprite {bob, total, 0u};
		m_fire_map.sprite = m_fire_sprite;
		m_fire_map.world_x = static_cast<eng::s16>(m_fire_cell_x * kTile);
		m_fire_map.world_y = static_cast<eng::s16>(m_fire_cell_y * kTile);
		m_fire_map.footprint_w = m_fire_w;
		m_fire_map.footprint_h = m_fire_h;
		m_fire_ready = true;
		return true;
	}

	/// Copia el frame actual del BOB opaco de la fogata en el plan del pase.
	bool draw_fire(eng::graphics::FramePlan& frame_plan) {
#if defined(DEMO_NO_FIRE)
		(void)frame_plan;
		m_fire_on_screen = false;
		return true;
#endif
		if (m_fire_group == 0xffffu) {
			m_fire_on_screen = false;
			return true;
		}
		eng::u16 tx = 0u, ry = 0u;
		m_fire_on_screen = fire_target(tx, ry);
		// La fogata es un BOB opaco independiente del parche de tiles: se anima
		// siempre que su frame de arte cambie, también en paradas ajenas y en
		// scroll. No depende de `focused_layer`.
		if (!m_fire_ready) {
			if (!m_backend.valid() || !prepare_fire_frames(*m_backend.get())) return false;
			if (!m_fire_ready) return true; // aún fuera de la ventana
		}
		if (!m_fire_on_screen) return true;
		const auto context = scene.sprite_context();
		const auto& target = context.targets[0];
		const auto view = scene.map_sprite_view(target.width, target.height);
		m_fire_map.frame = animator.frame_of(m_fire_group);
		// El scroll mueve el bloque opaco con el anillo; solo hay que
		// reescribirlo cuando cambia el frame de arte. Sin force, el BOB no
		// paga una copia por píxel desplazado.
		return m_fire_map.draw(frame_plan, target, view, false);
	}

#if defined(DEMO_DEBUG_ONE_CELL)
	/// Guarda una copia del destino de cada plano ANTES de ejecutar el plan.
	/// El checksum global anterior leía las filas de forma contigua, pero el
	/// destino está interleaved: cada fila de un plano dista row_bytes*planes.
	void capture_debug_jobs(const eng::graphics::FramePlan& plan) {
		bool has_masked = false;
		for (eng::u16 i = 0u; i < plan.blit_job_count(); ++i) {
			if (plan.blit_job(i).kind == eng::graphics::BlitJobKind::MaskedBobCookieCut) {
				has_masked = true;
				break;
			}
		}
		if (!has_masked) return;
		g_debug_anim_blit.magic = 0x414E494Du;
		g_debug_anim_blit.job_count = 0u;
		g_debug_anim_blit.mismatch_count = 0u;
		g_debug_anim_blit.pending = 1u;
		g_debug_anim_blit.cell = kDebugCell;

		const auto ctx = scene.sprite_context();
		const auto& target = ctx.targets[0];
		g_debug_anim_blit.target_base = reinterpret_cast<eng::u32>(target.planes.data());
		g_debug_anim_blit.plane_stride = target.plane_pointer_step();
		g_debug_anim_blit.row_bytes = target.row_bytes;
		g_debug_anim_blit.planes = target.plane_count;

		const eng::eng::TiledAnimationCell& cell = animator.cell(kDebugCell);
		const eng::s32 wx = static_cast<eng::s32>(cell.x) * kTile;
		const eng::s32 wy = static_cast<eng::s32>(cell.y) * kTile;
		eng::s32 sx = (wx - scene.bg().mapposx()) % kMapW;
		if (sx < 0) sx += kMapW;
		eng::s32 sy = (wy - scene.bg().mapposy() - kTile) % kMapH;
		if (sy < 0) sy += kMapH;
		const eng::s32 ry = (scene.bg().display_offset() + sy) % scene.bg().display_height();
		g_debug_anim_blit.screen_x = static_cast<eng::s16>(sx);
		g_debug_anim_blit.ring_y = static_cast<eng::s16>(ry);
		g_debug_anim_blit.camx = static_cast<eng::s16>(scene.bg().mapposx());
		g_debug_anim_blit.camy = static_cast<eng::s16>(scene.bg().mapposy());
		g_debug_anim_blit.display_offset = static_cast<eng::s16>(scene.bg().display_offset());

		for (eng::u16 i = 0u; i < plan.blit_job_count() && i < kDebugAnimMaxJobs; ++i) {
			const eng::graphics::BlitJob& job = plan.blit_job(i);
			if (job.kind != eng::graphics::BlitJobKind::MaskedBobCookieCut) continue;
			if (g_debug_anim_blit.job_count >= kDebugAnimMaxJobs) break;

			DebugAnimJob& out = g_debug_anim_blit.jobs[g_debug_anim_blit.job_count];
			out = {};
			out.dest = reinterpret_cast<eng::u32>(job.destination.cwords());
			out.source = reinterpret_cast<eng::u32>(job.source.cwords());
			out.mask = reinterpret_cast<eng::u32>(job.mask.cwords());
			out.words_per_row = job.words_per_row;
			out.height = job.height;
			out.kind = static_cast<eng::u8>(job.kind);
			out.minterm = static_cast<eng::u8>(job.minterm);

			const eng::u16 dest_row_words = static_cast<eng::u16>(
				job.destination_plane_stride_bytes / 2u);
			out.dest_row_words = dest_row_words;
			const eng::u16* dest = job.destination.cwords();
			const eng::u16* src = job.source.cwords();
			const eng::u16* msk = job.mask.cwords();
			if (dest == nullptr || src == nullptr || msk == nullptr ||
			    dest_row_words == 0u || job.words_per_row != 1u ||
			    job.height > kDebugAnimMaxRows) {
				out.mismatch = 1u;
				++g_debug_anim_blit.mismatch_count;
				++g_debug_anim_blit.job_count;
				continue;
			}
			for (eng::u16 row = 0u; row < job.height; ++row) {
				const eng::u16* dest_row = dest + static_cast<eng::u32>(row) * dest_row_words;
				const eng::u16 before = *dest_row;
				const eng::u16 source = src[row];
				const eng::u16 mask = msk[row];
				out.before[row] = before;
				out.checksum_before += before;
				out.checksum_source += source;
				out.checksum_mask += mask;
				out.checksum_expected +=
					(static_cast<eng::u32>(source) & mask) |
					(static_cast<eng::u32>(before) & (~static_cast<eng::u32>(mask) & 0xffffu));
			}
			out.checksum_after = 0u;
			++g_debug_anim_blit.job_count;
		}
	}

	/// Compara cada fila después del blit con el resultado del cookie-cut.
	void verify_debug_jobs() {
		if (g_debug_anim_blit.magic != 0x414E494Du || g_debug_anim_blit.pending == 0u) return;
		g_debug_anim_blit.pending = 0u;
		for (eng::u8 j = 0u; j < g_debug_anim_blit.job_count; ++j) {
			DebugAnimJob& job = g_debug_anim_blit.jobs[j];
			if (job.mismatch != 0u) continue;
			const eng::u16 dest_row_words = job.dest_row_words;
			const eng::u16* dest = reinterpret_cast<const eng::u16*>(job.dest);
			const eng::u16* src = reinterpret_cast<const eng::u16*>(job.source);
			const eng::u16* msk = reinterpret_cast<const eng::u16*>(job.mask);
			if (dest == nullptr || src == nullptr || msk == nullptr ||
			    dest_row_words == 0u || job.words_per_row != 1u) {
				job.mismatch = 1u;
				++g_debug_anim_blit.mismatch_count;
				continue;
			}
			eng::u32 sum = 0u;
			for (eng::u16 row = 0u; row < job.height; ++row) {
				const eng::u16* dest_row = dest + static_cast<eng::u32>(row) * dest_row_words;
				const eng::u16 actual = *dest_row;
				const eng::u32 expected =
					(static_cast<eng::u32>(src[row]) & msk[row]) |
					(static_cast<eng::u32>(job.before[row]) &
					 (~static_cast<eng::u32>(msk[row]) & 0xffffu));
				sum += actual;
				if (actual != expected) job.mismatch = 1u;
			}
			job.checksum_after = sum;
			if (job.mismatch != 0u) ++g_debug_anim_blit.mismatch_count;
		}
	}
#endif

	/// Pase de capas vivas: restaura/captura save-under y encola solo los
	/// cambios del tick actual. El presenter ejecuta el plan después del pase.
	bool draw_patch_pass(eng::graphics::FramePlan& frame_plan) {
		DEMO_PROF_BEGIN(1u);
		// El parche anota la caja de pantalla de los BOBs con el origen del
		// anillo ya desplazado por `advance_layer`.
		animator.set_display_offset(static_cast<eng::u16>(scene.bg().display_offset()));
		m_patch_busy = false;
		frame_plan.clear();
		// Tope del parche: 8 jobs por frame = el grupo mayor (4 celdas con máscara
		// variable × restore+frame; la captura inicial sustituye al restore, no
		// suma). Las celdas de silueta fija (agua) cuestan un blit. Con 6 el
		// grupo de 4 no cabe nunca y `pass_deferred` no termina; con 12 medido
		// peor: más jobs por frame suben el pico sin reducir el trabajo total.
		const eng::u16 patch_jobs = m_patch_active
			? (focused_cell_count() > 100u ? kPausePatchJobs : 4u) : 2u;
		frame_plan.set_blit_budget_limits({16384, 65536, patch_jobs, patch_jobs});
		// La fogata (BOB) se captura y pinta cada frame; el parche de tiles solo
		// actúa en parada. El límite 12 deja sitio a sus 2-3 jobs.
		if (!draw_fire(frame_plan)) {
			m_pass_failed = true;
			DEMO_PROF_END(1u);
			return false;
		}
		// Parche solo en parada: durante el scroll los picos del parche rompen la
		// cadencia (43-47 fps) y compiten con el haz en buffer único.
		const bool patch_now = m_patch_active;
		if (patch_now) {
			++m_patch_attempts;
#if defined(DEMO_BLIT_STATS) || defined(ENG_METRICS)
			m_patch_stats = {};
#if defined(DEMO_NO_PATCH)
			const bool patch_ok = true;
#else
			const bool patch_ok = scene.patch_animations(
				frame_plan, 0u, m_cell_save, &m_patch_stats);
#endif
#else
#if defined(DEMO_NO_PATCH)
			const bool patch_ok = true;
#else
			const bool patch_ok = scene.patch_animations(frame_plan, 0u, m_cell_save);
#endif
#endif
			if (!patch_ok) {
				m_pass_failed = true;
				DEMO_PROF_END(1u);
				return false;
			}
			if (frame_plan.blit_job_count() != 0u) m_last_patch_stats = m_patch_stats;
			if constexpr (eng::debug::metrics_enabled) {
				eng::debug::metrics.set(
					eng::debug::Metric::TiledGroupsScanned, m_patch_stats.groups_scanned);
				eng::debug::metrics.set(
					eng::debug::Metric::TiledGroupsPatched, m_patch_stats.groups_patched);
				eng::debug::metrics.set(
					eng::debug::Metric::TiledGroupsDeferred, m_patch_stats.groups_deferred);
				eng::debug::metrics.set(
					eng::debug::Metric::TiledCellsPatched, m_patch_stats.cells_patched);
				eng::debug::metrics.set(
					eng::debug::Metric::TiledCellsCulled, m_patch_stats.cells_culled);
				eng::debug::metrics.set(
					eng::debug::Metric::TiledBaseRestores, m_patch_stats.base_restores);
				if (m_patch_stats.groups_deferred != 0u) {
					eng::debug::metrics.event(
						eng::debug::Metric::TiledGroupsDeferred,
						m_patch_stats.groups_deferred);
				}
			}
		}
#if defined(DEMO_DEBUG_ONE_CELL)
		capture_debug_jobs(frame_plan);
#endif
		DEMO_PROF_END(1u);
		if constexpr (eng::debug::metrics_enabled) {
			frame_plan.finalize();
			const eng::graphics::BlitBudget& b = frame_plan.blit_budget();
			eng::debug::metrics.set(eng::debug::Metric::BlitJobs, b.jobs);
			eng::debug::metrics.set(eng::debug::Metric::BlitWords, b.words);
			eng::debug::metrics.set(eng::debug::Metric::BlitMaskedJobs, b.masked_jobs);
			eng::debug::metrics.set(eng::debug::Metric::BlitCopyJobs, b.copy_jobs);
		}
#if defined(DEMO_BLIT_STATS)
		frame_plan.finalize();
		const eng::graphics::BlitBudget& budget = frame_plan.blit_budget();
		DEMO_STAT_VALUE(0u, budget.jobs);
		DEMO_STAT_VALUE(1u, budget.words);
		DEMO_STAT_VALUE(2u, budget.masked_jobs);
		DEMO_STAT_VALUE(3u, budget.copy_jobs);
		DEMO_STAT_VALUE(4u, animator.group_count());
		DEMO_STAT_VALUE(5u, animator.tick());
		g_eng_frame_telemetry.frame = m_frame_index;
		g_eng_frame_telemetry.blit_jobs = budget.jobs;
		g_eng_frame_telemetry.blit_words = static_cast<eng::u16>(
			budget.words > 0xffffu ? 0xffffu : budget.words);
#endif
		m_patch_busy = frame_plan.blit_job_count() != 0u;
		return true;
	}

	void handle_input() {
		eng::os::Msg msg {};
		while (eng::os::system_port().pop(msg)) {
			if (msg.type == eng::os::MsgType::KeyDown || msg.type == eng::os::MsgType::KeyUp) {
				++m_key_events;
				m_last_key = msg.payload.key.code;
				if (msg.type != eng::os::MsgType::KeyDown) continue;
				const eng::u16 key = eng::ui::rawkey_to_key(
					static_cast<eng::u8>(msg.payload.key.code & 0x7fu), false);
				eng::s16 dx = 0;
				eng::s16 dy = 0;
				if (key == eng::ui::kKeyLeft || key == 'a') dx = -8;
				else if (key == eng::ui::kKeyRight || key == 'd') dx = 8;
				else if (key == eng::ui::kKeyUp || key == 'w') dy = -8;
				else if (key == eng::ui::kKeyDown || key == 's') dy = 8;
				if (dx == 0 && dy == 0) continue;
				m_manual_control = true;
				m_pause_frames = 0xffffu;
				m_camera_x = wrap_camera(m_camera_x + dx, kMapW);
				m_camera_y = wrap_camera(m_camera_y + dy, kMapH);
				m_compose_dirty = true;
				continue;
			}
			if (msg.type == eng::os::MsgType::MouseMove ||
			    msg.type == eng::os::MsgType::MouseButton) {
				++m_mouse_events;
				m_last_mouse_buttons = msg.payload.mouse.buttons;
				m_last_mouse_dx = msg.payload.mouse.dx;
				m_last_mouse_dy = msg.payload.mouse.dy;
				m_msg_cursor_x = msg.payload.mouse.x;
				m_msg_cursor_y = msg.payload.mouse.y;
				m_msg_cursor_valid = true;
			}
		}
	}

	void handle_mouse() {
		m_drag_panned = false;
		eng::input::MouseState mouse {};
		eng::amiga::poll_mouse(mouse, m_mouse_poll);
		if (m_msg_cursor_valid) {
			m_cursor_x = m_msg_cursor_x;
			m_cursor_y = m_msg_cursor_y;
		} else {
			m_cursor_x = static_cast<eng::s16>(m_cursor_x + mouse.dx);
			m_cursor_y = static_cast<eng::s16>(m_cursor_y + mouse.dy);
		}
		// Con el mini-SO activo, el mensaje es la fuente autoritativa del botón
		// (el registro CIA puede quedar latcheado en algunas configuraciones de
		// WinUAE). Sin mensajes, se usa el sondeo crudo.
		const bool left_down = m_msg_cursor_valid
			? (m_last_mouse_buttons & 1u) != 0u
			: mouse.left_button;
		if (m_cursor_x < 0) m_cursor_x = 0;
		if (m_cursor_x > static_cast<eng::s16>(kViewportW - 1u))
			m_cursor_x = static_cast<eng::s16>(kViewportW - 1u);
		if (m_cursor_y < 0) m_cursor_y = 0;
		if (m_cursor_y > static_cast<eng::s16>(kViewportH - 1u))
			m_cursor_y = static_cast<eng::s16>(kViewportH - 1u);
		if (left_down && !m_dragging) {
			m_manual_control = true;
			m_dragging = true;
			m_pause_frames = 0xffffu;
			m_drag_cursor_x = m_cursor_x;
			m_drag_cursor_y = m_cursor_y;
			m_drag_camera_x = m_camera_x;
			m_drag_camera_y = m_camera_y;
			m_cursor.set_shape(eng::ui::MapCursor::Shape::Hand);
			m_compose_dirty = true;
		} else if (!left_down && m_dragging) {
			m_dragging = false;
			m_cursor.set_shape(eng::ui::MapCursor::Shape::Arrow);
			m_compose_dirty = true;
		}
		if (m_dragging) {
			const eng::s32 target_x = wrap_camera(
				m_drag_camera_x - static_cast<eng::s32>(m_cursor_x - m_drag_cursor_x), kMapW);
			const eng::s32 target_y = wrap_camera(
				m_drag_camera_y - static_cast<eng::s32>(m_cursor_y - m_drag_cursor_y), kMapH);
			eng::s32 dx = target_x - m_camera_x;
			eng::s32 dy = target_y - m_camera_y;
			if (dx > kMapW / 2) dx -= kMapW;
			if (dx < -kMapW / 2) dx += kMapW;
			if (dy > kMapH / 2) dy -= kMapH;
			if (dy < -kMapH / 2) dy += kMapH;
			if (dx > kDragMaxStep) dx = kDragMaxStep;
			if (dx < -kDragMaxStep) dx = -kDragMaxStep;
			if (dy > kDragMaxStep) dy = kDragMaxStep;
			if (dy < -kDragMaxStep) dy = -kDragMaxStep;
			m_camera_x = wrap_camera(m_camera_x + dx, kMapW);
			m_camera_y = wrap_camera(m_camera_y + dy, kMapH);
			m_drag_panned = dx != 0 || dy != 0;
			m_compose_dirty = true;
		}
		if (mouse.dx != 0 || mouse.dy != 0) {
			m_last_mouse_dx = mouse.dx;
			m_last_mouse_dy = mouse.dy;
			m_compose_dirty = true;
		}
		m_cursor.move(m_cursor_x, m_cursor_y);
	}

	void update(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!ready) return;
		handle_input();
		handle_mouse();
		m_update_start = eng::debug::DebugPeripheral::cycle_counter();
		DEMO_PROF_FRAME();
		eng::debug::metrics.begin_frame(context.frame.frame_index);
		DEMO_PROF_BEGIN(0u);
		eng::s16 tour_dx = 0, tour_dy = 0;
		if (!m_manual_control) update_tour(tour_dx, tour_dy);
#if defined(DEMO_SCROLL_NOW)
		m_pause_frames = 0u;
#endif
		// Durante el arrastre no se parchea el bitmap: el scroll manual manda y
		// el salto (hasta 16 px/eje) no compite con el Blitter de las capas
		// vivas. Al soltar, el parche se reanuda en la misma parada. Para saltos
		// pequeños (<=6 px) esto deja margen para mantener 50 Hz.
		m_tour_paused = m_pause_frames != 0u;
		// Presupuesto de un solo grupo: cuando la fogata es la protagonista y
		// está en pantalla, su BOB ya se anima por sí solo; desactivar el parche
		// de tiles deja el frame dentro de un campo (agua/flores conservan el
		// último frame en esa parada). En las demás paradas el parche sigue
		// repartiendo capas vivas.
		bool fire_focus = focused_layer() == fire_layer();
#if defined(DEMO_FIRE_PROBE)
		fire_focus = true;
#endif
		m_patch_active = m_tour_paused && !m_drag_panned &&
				 !(m_fire_on_screen && fire_focus);
		m_frame_index = context.frame.frame_index;
		apply_animation_budget(m_patch_active);
		animator.set_tick(context.frame.frame_index);
		// M de régimen: el primer frame de la parada incluye la pasada completa
		// de llegada. Se mide, y desde el segundo frame se reinicia para que M
		// describa el coste estable de la animación, no la transición.
		if (m_tour_paused) {
			if (m_pause_warmup == 2u) {
				m_pause_warmup = 1u;
			} else if (m_pause_warmup == 1u) {
				g_work_max = 0u;
				m_pause_warmup = 0u;
			}
		} else {
			m_pause_warmup = 0u;
		}
		m_pass_failed = false;
		m_patch_busy = false;
		presenter.frame(backend);
		if (!presenter.last_frame_ok()) {
			ready = false;
			eng::debug::mark_failed(g_eng_run_status,
				m_pass_failed ? Fail::AnimationDraw : Fail::Presenter);
			return;
		}
#if defined(DEMO_DEBUG_ONE_CELL)
		verify_debug_jobs();
#endif
		DEMO_PROF_END(0u);
#if defined(DEMO_BLIT_STATS)
		const eng::graphics::BlitBudget& budget =
			presenter.actor_plan().blit_budget();
#endif
		DEMO_PROF_BEGIN(3u);
		// Con la cámara quieta y sin flip, la copperlist no cambia: el parche
		// escribe en el bitmap, no en los registros de scroll. Recomponer cada
		// frame era ~51k ciclos de CPU sin ningún trabajo visible.
		if (m_compose_dirty || tour_dx != 0 || tour_dy != 0) {
			if (!presenter.compose(backend)) {
				ready = false;
				eng::debug::mark_failed(g_eng_run_status, Fail::ComposeFrame);
				return;
			}
			m_compose_dirty = false;
		}
		DEMO_PROF_END(3u);
		DEMO_PROF_BEGIN(4u);
		// El HUD de host cambia de frame cada VBlank, pero rehacer su texto
		// cuesta ~52k ciclos. Se refresca cada 8 frames en parada y 16 en scroll
		// y se evita en los frames de parche para no subir el pico; si el parche
		// encadena más de 8 frames se fuerza uno para que el contador no se
		// congele.
		constexpr eng::u8 kHudMaxBusyFrames = 8u;
		// El HUD de host se alimenta **cada frame** para que el contador de fps
		// sea real; el texto se redibuja a menor cadencia (16 frames en scroll,
		// 8 en parada) para no cruzar al host en cada frame.
		const eng::u32 hud_clock = eng::debug::prof_clock();
		host_hud.tick(context.frame.frame_index, hud_clock);
#if defined(DEMO_FPS_GATE)
		// Gate de regresión: si `host_hud.tick` deja de alimentar la ventana,
		// el contador se queda en 0.0 y la demo falla de forma controlada.
		if (context.frame.frame_index >= 60u && host_hud.fps10() == 0u) {
			eng::debug::mark_failed(g_eng_run_status, Fail::HudFps);
		}
#endif
		// Máscaras: 7 = cada 8 frames en parada, 15 = cada 16 en scroll.
		const eng::u32 hud_mask = m_tour_paused ? 7u : 15u;
		if ((context.frame.frame_index & hud_mask) == 0u) m_hud_pending = true;
		if (m_patch_busy) {
			if (m_hud_busy_frames < kHudMaxBusyFrames) ++m_hud_busy_frames;
		} else {
			m_hud_busy_frames = 0u;
		}
		if (m_hud_pending && (!m_patch_busy || m_hud_busy_frames >= kHudMaxBusyFrames)) {
			m_hud_busy_frames = 0u;
			eng::util::TextLine<160> stats;
			stats << "K=" << m_key_events << " MS=" << m_mouse_events
			      << " B=" << m_last_mouse_buttons
			      << " d=" << (m_dragging ? 1u : 0u)
			      << " m=" << (m_manual_control ? 1u : 0u)
			      << " k=" << m_last_key << " dx=" << m_last_mouse_dx << " dy=" << m_last_mouse_dy
			      << " C=" << m_cursor_x << "," << m_cursor_y
			      << " X=" << scene.bg().mapposx() << " Y=" << scene.bg().mapposy()
			      << " A=" << animator.frame_of(m_hud_anim_group) << " G=" << animator.group_count()
			      << " O=" << m_object_count
			      << " V=" << scene.bg().visible_anim_cells()
			      << " W=" << g_work_cycles << " M=" << g_work_max;
#if defined(DEMO_PROF)
			// Coste medio por frame de las secciones del demo (miles de ciclos):
			// 0=scroll+execute, 1=parche (construcción), 2=parche (execute),
			// 3=compose, 4=HUD. Diagnóstico de reparto, no camino de producción.
			const eng::u32 pf = eng::debug::g_eng_prof.frames != 0u
				? eng::debug::g_eng_prof.frames : 1u;
			stats << " P=" << (eng::debug::g_eng_prof.cycles[0] / pf / 1000u) << '/'
			      << (eng::debug::g_eng_prof.cycles[1] / pf / 1000u) << '/'
			      << (eng::debug::g_eng_prof.cycles[2] / pf / 1000u) << '/'
			      << (eng::debug::g_eng_prof.cycles[3] / pf / 1000u) << '/'
			      << (eng::debug::g_eng_prof.cycles[4] / pf / 1000u)
			      << " Q=" << (eng::debug::g_eng_prof.max_cycles[1] / 1000u)
			      << " N=" << eng::debug::g_eng_prof.calls[1];
#endif
#if defined(DEMO_BLIT_STATS)
			stats << " J=" << budget.jobs << " B0=" << m_last_patch_stats.cells_patched_by_layer[0]
			      << " B1=" << m_last_patch_stats.cells_patched_by_layer[1]
			      << " B2=" << m_last_patch_stats.cells_patched_by_layer[2]
			      << " S=" << m_cell_save.used() << " F=" << m_cell_save.failures();
#if defined(DEMO_DEBUG_ONE_CELL)
			stats << " M=" << g_debug_anim_blit.mismatch_count
			      << " N=" << g_debug_anim_blit.job_count;
#endif
#endif
#if !defined(DEMO_NO_HOST_HUD)
			host_hud.draw(backend.debug(), "207 TILED LIVE", kVersion,
				      context.frame.frame_index, hud_clock, stats.c_str());
#endif
			m_hud_pending = false;
		}
		DEMO_PROF_END(4u);
		m_update_cycles = eng::debug::DebugPeripheral::cycle_counter() - m_update_start;
		// Telemetría de cámara para el gate de entrada: el runner lee `detail`
		// por el canal lateral después de inyectar el ratón.
		g_eng_run_status.detail =
			(static_cast<eng::u32>(static_cast<eng::u16>(m_camera_x)) << 16u) |
			static_cast<eng::u16>(m_camera_y);
	}
	void render(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		m_render_start = eng::debug::DebugPeripheral::cycle_counter();
		m_render_cycles = eng::debug::DebugPeripheral::cycle_counter() - m_render_start;
		g_work_cycles = m_update_cycles + m_render_cycles;
		if (g_work_cycles > g_work_max) g_work_max = g_work_cycles;
		eng::debug::probe_when_ready(g_eng_run_status, context.frame.frame_index);
	}
};

bool DemoGame::FramePass::draw_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&) {
	return game->draw_patch_pass(plan);
}

bool DemoGame::FramePass::after_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&,
				       eng::Span<const eng::graphics::DirtyRect>) {
	(void)plan;
	return true;
}

} // namespace

inline void* operator new(eng::usize, void* ptr) noexcept { return ptr; }

alignas(eng::amiga::AmigaBackend) static eng::u8 g_backend_storage[sizeof(eng::amiga::AmigaBackend)] {};
alignas(DemoGame) static eng::u8 g_game_storage[sizeof(DemoGame)] {};

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend& backend =
		*::new (static_cast<void*>(g_backend_storage)) eng::amiga::AmigaBackend {};
	DemoGame& game = *::new (static_cast<void*>(g_game_storage)) DemoGame {};
	eng::Engine engine {backend, game};
	// Toma de control del SO: el bucle IRQ puede usar Wait() sin que el
	// planificador de AmigaDOS apague el latido de VBlank.
	if (!backend.takeover_system()) return 0;
	(void)eng::os::init(engine, static_cast<eng::u8>(eng::os::InputKeyboard | eng::os::InputMouse));
	eng::os::set_mouse_bounds(static_cast<eng::s16>(kViewportW - 1u),
				  static_cast<eng::s16>(kViewportH - 1u));
	// La 207 tiene trabajo variable por frame (parche/visitante) y bajo el SO
	// vivo el despertar por `Wait()` puede perderse (familia 212/DT-011). La
	// espera activa de VPOSR es la receta estable; el latido sigue por IRQ.
	backend.set_vblank_sleep(false);
	engine.run_frames(0xffffu);
	return 0;
}
