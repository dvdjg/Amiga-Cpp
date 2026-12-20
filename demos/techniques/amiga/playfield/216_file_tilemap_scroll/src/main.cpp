// Demo 216: consumidor A500 de un tilemap y su paleta cargados de disco con
// `TilemapFile` + `PaletteFile`. El terreno no usa manifiesto ni paleta compilada:
// banco, celdas y paleta se leen de `dh1:`; `run_demo` llama a `prestart()` antes
// del takeover, con AmigaDOS vivo, para bombear la E/S. Después `App` conduce la
// capa y el juego solo mueve la cámara.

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
constexpr eng::u16 kMinColors = 1u << kPlanes;
constexpr eng::u32 kReadyDetail = 0x02160000u;
constexpr eng::u8 kMaxPumpSteps = 4u;

using Layer = eng::TileScroll<eng::amiga::AmigaBackend, kWidth, kHeight, kPlanes, 0u, kMapPeriod>;
using File = eng::TilemapFile<3072u, 16384u>;
using Palette = eng::res::PaletteFile<32u>;

struct FileTileGalaxy {
	Layer m_layer {};
	File m_file {1u, 2u};
	Palette m_palette_file {3u};
	eng::playfield::TilemapView m_view {};
	eng::s32 m_cam_x = 0;
	eng::s32 m_cam_y = 0;
	bool m_loaded = false;
	bool m_ready = false;

	/// Hook de `run_demo`: AmigaDOS sigue vivo antes del takeover. `file_pump` resuelve
	/// una lectura pendiente por llamada y publica su `FileDone`; cada lector filtra por cookie.
	void prestart() {
		if (!m_palette_file.begin("dh1:terrain.palette")) return;
		if (!m_file.begin("dh1:terrain.bank", "dh1:terrain.ids", 48u, kMapCols, kMapRows)) {
			m_palette_file.reset();
			return;
		}
		for (eng::u8 i = 0u; i < kMaxPumpSteps && (m_file.pending() || m_palette_file.pending()); ++i) {
			(void)eng::os::file_pump();
		}
		eng::os::Msg msg {};
		auto& port = eng::os::system_port();
		while (port.pop(msg)) {
			(void)m_palette_file.on_msg(msg);
			(void)m_file.on_msg(msg);
		}
		m_loaded = m_file.done() && m_palette_file.done() && !m_file.failed() &&
			   !m_palette_file.failed();
	}

	void init(auto& app) {
		if (!m_loaded) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_view = m_file.view();
		if (!m_view.valid() || m_palette_file.count() < kMinColors) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_view.palette = m_palette_file.words();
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
	// 300K chip (bitplanes + copper + ring), 16K slow (estado y buffers de fichero).
	eng::MemoryConfig memory {300u * 1024u, 16u * 1024u, 0u};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Polling);
}
