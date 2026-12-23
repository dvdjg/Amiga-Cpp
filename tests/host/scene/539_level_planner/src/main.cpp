// Test HOST-539: planner de escena para tilemap (`apply_scene_plan`, §7).
// Verifica que el planner elige Single/Dpf desde el `ScenePlan`, siembra la config
// (`XlimitedSceneConfigT`) y rechaza Bands/Unsupported sin tocarla.

#include <cstdio>

#include <eng/scene/dpf_plan.hpp>

namespace {

int failures = 0;
void check(bool ok, const char* msg) {
	if (!ok) {
		std::printf("  [FAIL] %s\n", msg);
		++failures;
	}
}

using eng::scene::apply_scene_plan;
using eng::scene::LayerPlacement;
using eng::scene::LayerRole;
using eng::scene::ScenePlan;
using eng::scene::SceneStrategy;

eng::playfield::ScrollPlan make_scroll(eng::u16* pal) {
	eng::playfield::ScrollPlan s {};
	s.viewport_w = 352u;
	s.viewport_h = 208u;
	s.tile_w = 16u;
	s.tile_h = 16u;
	s.planes = 4u;
	s.display_height = 240u;
	s.tilemap.palette = eng::PaletteWords {pal, 16u};
	return s;
}

void test_single() {
	eng::u16 pal[16] {};
	pal[0] = 0x234u;
	ScenePlan<4u> plan {};
	(void)plan.add(LayerRole::Background, LayerPlacement {}, make_scroll(pal));
	check(plan.strategy() == SceneStrategy::Single, "una capa full es Single");

	eng::playfield::XlimitedSceneConfigT<eng::playfield::TileLayerMap> cfg {};
	cfg.dpf.enabled = true; // el planner debe apagarlo en Single
	check(apply_scene_plan(cfg, plan), "apply_scene_plan acepta Single");
	check(cfg.viewport_w == 352u && cfg.viewport_h == 208u, "viewport sembrado");
	check(cfg.tile_width == 16u && cfg.tile_height == 16u && cfg.planes == 4u,
	      "geometria de tile/planos sembrada");
	check(cfg.display_height == 240u && cfg.palette.size() == 16u &&
		      cfg.palette.data()[0] == 0x234u,
	      "altura/paleta sembradas");
	check(!cfg.dpf.enabled && !cfg.dpf.fg_canvas && !cfg.dpf.foreground_is_pf2,
	      "Single apaga DPF");
}

void test_dpf() {
	eng::u16 pal[16] {};
	ScenePlan<4u> plan {};
	const auto scroll = make_scroll(pal);
	(void)plan.add(LayerRole::Background, LayerPlacement {}, scroll);
	(void)plan.add(LayerRole::Foreground, LayerPlacement {0u, 0u, 2u}, scroll);
	check(plan.strategy() == SceneStrategy::Dpf, "BG+FG full es Dpf");

	eng::playfield::XlimitedSceneConfigT<eng::playfield::TileLayerMap> cfg {};
	check(apply_scene_plan(cfg, plan), "apply_scene_plan acepta Dpf");
	check(cfg.dpf.enabled && cfg.dpf.foreground_is_pf2, "Dpf puebla roles/pf2");
}

void test_rejects() {
	eng::playfield::XlimitedSceneConfigT<eng::playfield::TileLayerMap> cfg {};
	cfg.viewport_w = 123u;
	cfg.palette = {};
	ScenePlan<4u> bands {};
	(void)bands.add(LayerRole::Background, LayerPlacement {0u, 100u, 0u});
	(void)bands.add(LayerRole::Foreground, LayerPlacement {100u, 100u, 0u});
	check(bands.strategy() == SceneStrategy::Bands, "dos bandas es Bands");
	check(!apply_scene_plan(cfg, bands), "Bands se rechaza");
	check(cfg.viewport_w == 123u && cfg.palette.empty(), "el rechazo no toca la config");

	ScenePlan<4u> three {};
	(void)three.add(LayerRole::Background, LayerPlacement {});
	(void)three.add(LayerRole::Foreground, LayerPlacement {});
	(void)three.add(LayerRole::Overlay, LayerPlacement {});
	check(three.strategy() == SceneStrategy::Unsupported, "tres full es Unsupported");
	check(!apply_scene_plan(cfg, three), "Unsupported se rechaza");

	ScenePlan<4u> empty {};
	check(!apply_scene_plan(cfg, empty), "Empty se rechaza");
}

} // namespace

int main() {
	test_single();
	test_dpf();
	test_rejects();
	if (failures == 0) {
		std::printf("OK: planner de escena (Single/Dpf/rechazos) validado.\n");
		return 0;
	}
	std::printf("FAIL: %d comprobaciones\n", failures);
	return 1;
}
