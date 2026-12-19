// Demo 216: consumidor A500 de un tilemap cargado de disco con `eng::TilemapFile`.
// El terreno no usa manifiesto: `TilemapFile` lee banco y celdas de `dh1:` y entrega
// un `TilemapView` que se liga a `eng::TileScroll`. La carga se bombea antes de que
// `App::start()` tome el display, porque el takeover apaga las IRQ que AmigaDOS
// necesita para completar la E/S; después el juego solo mueve la cámara.

#include <eng/api/api.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 208u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kPlanes = 3u;
constexpr eng::u16 kMapPeriod = 40u;
constexpr eng::u16 kMapCols = 256u;
constexpr eng::u16 kMapRows = 32u;
constexpr eng::u32 kReadyDetail = 0x02160000u;
constexpr eng::u8 kMaxPumpSteps = 4u;

using Layer = eng::TileScroll<eng::amiga::AmigaBackend, kWidth, kHeight, kPlanes, 0u, kMapPeriod>;
using File = eng::TilemapFile<3072u, 16384u>;

eng::u16 g_palette[32] {
	0x012u, 0x352u, 0x584u, 0x7b5u, 0x531u, 0x963u, 0x36bu, 0xfe9u,
	0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u,
	0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u,
	0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u, 0x000u,
};

struct FileTileGalaxy {
	Layer m_layer {};
	File m_file {};
	eng::playfield::TilemapView m_view {};
	eng::s32 m_cam_x = 0;
	eng::s32 m_cam_y = 0;
	bool m_ready = false;

	/// Abre y bombea banco y celdas antes de que `App::start()` tome el display. El
	/// takeover apaga las IRQ del sistema; dejar E/S de AmigaDOS para `init`/`update`
	/// bloquearía la tarea. `file_pump` resuelve una lectura pendiente por llamada y
	/// publica su `FileDone` en el puerto del sistema.
	void preopen() {
		if (!m_file.begin("dh1:terrain.bank", "dh1:terrain.ids", 48u, kMapCols, kMapRows,
				  eng::PaletteWords {g_palette, 32u})) {
			return;
		}
		for (eng::u8 i = 0u; i < kMaxPumpSteps && m_file.pending(); ++i) {
			(void)eng::os::file_pump();
		}
		eng::os::Msg msg {};
		while (eng::os::system_port().pop(msg)) (void)m_file.on_msg(msg);
		m_ready = m_file.done();
	}

	void init(auto& app) {
		if (!m_ready) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_view = m_file.view();
		if (!m_view.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		eng::playfield::ScrollPlan plan {};
		plan.viewport_w = kWidth;
		plan.viewport_h = kHeight;
		plan.tile_w = kTile;
		plan.tile_h = kTile;
		plan.planes = kPlanes;
		plan.map_period_words = kMapPeriod;
		plan.tilemap = m_view;
		m_layer.set_plan(plan);
		m_layer.track_camera(&m_cam_x, &m_cam_y);
		if (!app.add_scroll_layer(m_layer, eng::scene::LayerRole::Background,
					  eng::scene::LayerPlacement {})) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		// La capa ya se inicializó con el tilemap real: no hace falta ningún mapa provisional.
		m_ready = true;
	}

	void update(auto& app) {
		if (!m_ready) return;
		m_cam_x = static_cast<eng::s32>((app.frame() * 2u) % (kMapPeriod * kTile));
	}

	void render(auto& app) {
		if (m_ready && app.frame() >= 4u) eng::amiga::mark_ready(kReadyDetail);
		eng::debug::probe_when_ready(eng::debug::g_eng_run_status, app.frame());
	}
};

/// Adaptador mínimo `App` <- demo. El `main` construye `App` a mano para poder
/// bombear `TilemapFile` antes de `App::start()`; la fachada de capa sigue siendo `App`.
struct DemoHost {
	FileTileGalaxy& demo;
	void init(auto& app) { demo.init(app); }
	void update(auto& app) { demo.update(app); }
	void render(auto& app) { demo.render(app); }
};

} // namespace

FileTileGalaxy g_game {};

int main() {
	eng::amiga::ensure_boot();
	eng::debug::reset(eng::debug::g_eng_run_status);
	eng::debug::mark_init_started(eng::debug::g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	// 300K chip (bitplanes + copper + ring), 16K slow (estado y buffers del file).
	if (!backend.configure_memory({300u * 1024u, 16u * 1024u, 0u})) {
		eng::debug::mark_failed(eng::debug::g_eng_run_status, eng::debug::BootFail::Memory);
		return 0;
	}
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 1u;
	// La E/S de AmigaDOS debe completarse antes del takeover de `App::start()`.
	g_game.preopen();
	DemoHost host {g_game};
	eng::App app {backend, host, backend.memory_manager()};
	if (!app.set_display(display) || !app.start()) {
		eng::debug::mark_failed(eng::debug::g_eng_run_status, eng::debug::BootFail::Display);
		return 0;
	}
	app.run_polling();
	return 0;
}
