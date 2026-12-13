// Demo 215: consumidor A500 de un tilemap registrado por manifiesto.
// El juego solo liga `app.load<TilemapView>` a `eng::TileScroll` y avanza la cámara;
// no construye banco, no abre MapBundle y no conoce FramePlan/Copper.

#include <eng/api/api.hpp>
#include <eng/platform/amiga/entry.hpp>

#include "assets.manifest.hpp"

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 208u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u8 kPlanes = 3u;
constexpr eng::u16 kMapPeriod = 40u;
constexpr eng::u32 kReadyDetail = 0x02150000u;

using Layer = eng::TileScroll<eng::amiga::AmigaBackend, kWidth, kHeight, kPlanes, 0u, kMapPeriod>;

struct AssetScrollGame {
	Layer m_layer {};
	eng::playfield::TilemapView m_view {};
	eng::s32 m_cam_x = 0;
	eng::s32 m_cam_y = 0;

	void init(auto& app) {
		auto& assets = app.game_assets();
		if (!asset_scroll::register_assets(assets)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		const auto palette = assets.palette("pal");
		m_view = app.template load<eng::playfield::TilemapView>("terrain");
		if (!m_view.valid() || palette.empty()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_view.palette = eng::PaletteWords {palette.data(), palette.size()};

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
		}
	}

	void update(auto& app) {
		m_cam_x = static_cast<eng::s32>((app.frame() * 2u) % (kMapPeriod * kTile));
	}

	void render(auto& app) {
		if (app.frame() >= 4u) eng::amiga::mark_ready(kReadyDetail);
		eng::debug::probe_when_ready(eng::debug::g_eng_run_status, app.frame());
	}
};

} // namespace

int main() {
	AssetScrollGame game {};
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 1u;
	eng::MemoryConfig memory {300u * 1024u, 16u * 1024u, 0u};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Polling);
}
