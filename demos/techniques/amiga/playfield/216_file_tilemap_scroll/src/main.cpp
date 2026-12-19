// Demo 216: consumidor A500 de un tilemap cargado de disco con `eng::TilemapFile`.
// El terreno no usa manifiesto: `TilemapFile` lee banco y celdas de `dh1:` y entrega
// un `TilemapView` que se liga a `eng::TileScroll`. `run_demo` llama a `prestart()`
// antes del takeover, con AmigaDOS vivo, para bombear la E/S; después `App` conduce
// la capa y el juego solo mueve la cámara.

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
	bool m_loaded = false;
	bool m_ready = false;

	/// Hook de `run_demo`: AmigaDOS sigue vivo antes del takeover. `file_pump` resuelve
	/// una lectura pendiente por llamada y publica su `FileDone` en el puerto del sistema.
	void prestart() {
		if (!m_file.begin("dh1:terrain.bank", "dh1:terrain.ids", 48u, kMapCols, kMapRows,
				  eng::PaletteWords {g_palette, 32u})) {
			return;
		}
		for (eng::u8 i = 0u; i < kMaxPumpSteps && m_file.pending(); ++i) {
			(void)eng::os::file_pump();
		}
		eng::os::Msg msg {};
		while (eng::os::system_port().pop(msg)) (void)m_file.on_msg(msg);
		m_loaded = m_file.done();
	}

	void init(auto& app) {
		if (!m_loaded) {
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

} // namespace

int main() {
	FileTileGalaxy game {};
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 1u;
	// 300K chip (bitplanes + copper + ring), 16K slow (estado y buffers del file).
	eng::MemoryConfig memory {300u * 1024u, 16u * 1024u, 0u};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Polling);
}
