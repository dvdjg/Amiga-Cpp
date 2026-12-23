// Demo 206: mapa de Tiled cocinado en host y renderizado con la familia XLimited.
//
// El Tiled project `Beginning Fields` se compone en `tools/tiled/compose-map.mjs`,
// se cocina a EHB con `tools/tiled/cook-map.mjs` y se consume aquí como banco
// interleaved prehecho + mapa de índices. La demo solo mueve la cámara: no parsea
// TMX/TSX/PNG, no cuantiza y no transforma índices en el Amiga.
//
// La selección de perfil/paleta se registra en
// `out/assets/tiled/beginning-fields/proposal.md` (16c/32c/EHB); este build usa
// `selected/` (EHB por la capa de sombras). Cambiar el perfil es volver a cocinar
// y recompilar; el código de la demo no cambia.
//
//   bash tools/build/build-demo.sh demos/techniques/amiga/playfield/206_tiled_beginning_fields_baked --debug --clean
//   bash tools/run/run-demo.sh demos/techniques/amiga/playfield/206_tiled_beginning_fields_baked

#include <eng/api/api.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <proto/exec.h>
#include <exec/execbase.h>

#include "support/gcc8_c_support.h"

// MapBundle y banco cocinados (perfil seleccionado).
#include "../../../../../../out/assets/tiled/beginning-fields/selected/map_bundle.h"

struct ExecBase* SysBase = nullptr;

extern "C" {
__attribute__((used)) volatile eng::debug::RunStatus g_eng_run_status {
	eng::debug::run_status_magic,
	eng::debug::run_status_version,
	static_cast<eng::u16>(eng::debug::RunState::Cold),
	0,
	0,
};
}

// Banco de bloques interleaved ya cocido en host (sin copia en Chip).
__asm__(".section tiles.MEMF_CHIP, \"aw\"\n"
	".globl g_tiled_bank\ng_tiled_bank:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields/selected/tilebank.xlimited.bin\"\n"
	".globl g_tiled_bank_size\ng_tiled_bank_size:\n"
	".long . - g_tiled_bank");
extern "C" const unsigned char g_tiled_bank[];
extern "C" const unsigned int g_tiled_bank_size;

namespace {

namespace playfield = eng::playfield;

constexpr eng::u16 kTile = 16u;
constexpr eng::u16 kViewportW = 320u;
constexpr eng::u16 kViewportH = 256u;
constexpr eng::u8 kPlanes = TILED_MAP_PLANES;
constexpr eng::u16 kPaletteCount = (kPlanes == 6u) ? 32u : (1u << kPlanes);
constexpr eng::debug::Version kVersion {1u, 0u};
constexpr eng::u32 kReadyDetail = 0x20600000u;

// X-only: el anillo del corkscrew se dimensiona con el viewport; Y queda fijo.
constexpr playfield::ScrollConsts kScrollConsts {
	kTile, kTile, kViewportH, static_cast<eng::u32>(kViewportH) * kPlanes, kPlanes};

enum class Fail : eng::u32 {
	Memory = 0x00020601u,
	MapAsset = 0x00020605u,
	SceneBegin = 0x00020602u,
	Fill = 0x00020603u,
	ComposeInit = 0x00020604u,
	Blitter = 0x00020610u,
	ComposeFrame = 0x00020611u,
};

eng::u16 g_palette[32] {};
// Arenas del bundle `EGMP` v3: `EPOL` trae 408 polígonos (sin EOBJ); el `Level` las
// recibe como vistas no propietarias y deben sobrevivir al nivel/presenter.
constexpr eng::u16 kPolygonCapacity = 512u;
constexpr eng::u16 kPolygonVertexCapacity = 8192u;
eng::map::CollisionPolygonView g_polygons[kPolygonCapacity] {};
eng::s16 g_polygon_vertices[kPolygonVertexCapacity] {};

void build_palette(const eng::Level& level) {
	const eng::Level::AssetView& map = level.asset();
	// El bundle ya trae palabras Amiga 0x0RGB; en EHB solo se cargan las 32 bases
	// y el hardware deriva los half (COLOR32..63).
	const eng::u16 count = map.palette_count() < kPaletteCount ? map.palette_count() : kPaletteCount;
	for (eng::u16 i = 0u; i < count; ++i) g_palette[i] = map.palette_word(i);
}

using DemoScene = playfield::LevelPresenter<kScrollConsts, eng::amiga::AmigaBackend>::Scene;

/// 206 no tiene actores; el pase vacío valida el camino del presenter con
/// `LevelFramePass` (scroll → actores → compose → install).
struct DemoPass final : playfield::LevelFramePass<DemoScene> {
	bool draw_actors(eng::graphics::FramePlan&, eng::Level&, DemoScene&) override {
		return true;
	}
};

struct DemoGame {
	playfield::LevelPresenter<kScrollConsts, eng::amiga::AmigaBackend> presenter {};
	DemoPass pass {};
	eng::debug::HostHud host_hud {};
	eng::s16 direction = 1;
	eng::s32 camera_x = 0;
	eng::u32 frame_of_day = 0u;
	bool ready = false;

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		eng::debug::mark_init_started(g_eng_run_status);
		if (!backend.configure_memory({176u * 1024u, 16u * 1024u, 8u * 1024u})) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Memory);
			return;
		}
		eng::LevelOpenOptions open_options {};
		open_options.polygon_storage = {g_polygons, kPolygonCapacity};
		open_options.polygon_vertices = {g_polygon_vertices, kPolygonVertexCapacity};
		if (!presenter.open({kMapBundle, sizeof(kMapBundle)}, open_options)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		if (presenter.level().asset().planes() != kPlanes || !presenter.level().asset().palette_count()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		build_palette(presenter.level());

		playfield::XlimitedSceneConfigT<eng::Level::LayerView>& cfg = presenter.config();
		cfg.fetch_mode = 0u;
		cfg.y_mode = playfield::AxisPolicy::Off;
		cfg.direction = playfield::DirectionPolicy::Bidirectional;
		cfg.display_height = kViewportH;
		cfg.max_step = 4u;
		cfg.blocks_prebuilt = g_tiled_bank;
		cfg.blocks_prebuilt_size = g_tiled_bank_size;
		cfg.palette = g_palette;
		presenter.set_frame_pass(pass);
		presenter.track_camera(&camera_x);
		if (!presenter.begin(backend.memory_manager(), backend)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::SceneBegin);
			return;
		}
		ready = true;
		eng::debug::mark_ready(g_eng_run_status, kReadyDetail);
	}

	void update(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!ready) return;
		// Cambia de sentido cada 400 frames para que la secuencia de visión vea
		// ambos recorridos sin que la cámara salga del mundo toroidal.
		if ((context.frame.frame_index % 400u) == 0u && context.frame.frame_index != 0u) direction = static_cast<eng::s16>(-direction);
		camera_x += static_cast<eng::s32>(direction) * 2;
		presenter.frame(backend);
		++frame_of_day;
		// Overlay de host por DT-052: `tick` cada frame para la ventana de fps y
		// `draw` cada 128 frames (cada draw cruza a UaeLib y puede costar un VBlank).
		const eng::u32 frame = context.frame.frame_index;
		host_hud.tick(frame, eng::debug::prof_clock());
		if ((frame & 127u) == 0u) {
			eng::util::TextLine<64> stats;
			stats << "X=" << presenter.scene().bg().mapposx() << " T="
			      << presenter.level().asset().tile_count() << " P=" << eng::u16(kPlanes);
			host_hud.draw(backend.debug(), "206 TILED BAKED", kVersion, frame,
				      eng::debug::prof_clock(), stats.c_str());
		}
	}

	void render(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		// El presenter compone e instala en `frame`; render solo dibuja el HUD.
		eng::debug::probe_when_ready(g_eng_run_status, context.frame.frame_index);
	}
};

} // namespace

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	DemoGame game {};
	eng::Engine engine {backend, game};
	engine.run_frames_polling(0xffffu);
	return 0;
}
