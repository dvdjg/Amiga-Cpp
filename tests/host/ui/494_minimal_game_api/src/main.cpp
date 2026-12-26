// ============================================================================
// Test HOST-494: contrato de compilacion del juego minimo de alto nivel.
// ============================================================================
//
// El cuerpo del juego debe seguir siendo ~30 lineas de fachada: Screen + input +
// present, sin FramePlan, planos, memoria, backend ni registros. El backend de este
// test solo existe para instanciar el tipo App; no se construye ni se ejecuta.
//
//   bash tools/run-host-tests.sh tests/host/api/494_minimal_game_api

#include <cstdio>

#include <eng/api/api.hpp>

namespace {

struct MockAssets {
	eng::AudioSample sample(eng::util::StringView) const { return {}; }
	template <class T>
	T load(eng::util::StringView) const { return {}; }
};

struct MockAudio {
	eng::s32 play_sfx(eng::AudioSample, eng::s16) { return 0; }
};

struct MockBackend {
	MockAssets asset_table {};
	MockAudio mixer {};

	void boot() {}
	void wait_vblank() {}
	MockAssets& assets() { return asset_table; }
	MockAssets& game_assets() { return asset_table; }
	MockAudio& audio() { return mixer; }
};

struct MiniGame {
	eng::s16 x = 144;
	eng::s16 y = 112;

	void init(auto&) {}

	void update(auto& app) {
		auto& in = app.input();
		if (in.pad0.left) x = static_cast<eng::s16>(x - 2);
		if (in.pad0.right) x = static_cast<eng::s16>(x + 2);
		if (in.pad0.up) y = static_cast<eng::s16>(y - 2);
		if (in.pad0.down) y = static_cast<eng::s16>(y + 2);
	}

	void render(auto& app) {
		auto screen = app.screen();
		screen.clear(0u);
		(void)screen.fill_box(eng::Box {x, y, 16u, 16u}, 1u);
		app.present();
	}
};

using MiniApp = eng::App<MockBackend, MiniGame>;
static_assert(requires(MiniApp& app, MiniGame& game) {
	game.init(app);
	game.update(app);
	game.render(app);
});
static_assert(requires(MiniApp& app) { app.play_sfx("boom"); });
static_assert(requires(MiniApp& app) { app.load<eng::AudioSample>("boom"); });
static_assert(requires(const MiniApp& app) { app.frame_budget().blit.jobs; });
static_assert(requires(MiniApp& app) { app.pulse_palette(1u, 2u, 0x0fffu, 2u); });
static_assert(requires(MiniApp& app) { app.set_frame_effects(eng::FrameEffects {}); });
static_assert(requires(const MiniApp& app) { app.effect_caps().palette_patch; });
static_assert(requires(MiniApp& app, eng::BackgroundLayer& layer) {
	app.add_background_layer(layer);
	app.draw_background_layers();
});

} // namespace

int main() {
	// Informe unico de presupuesto (J4): `within_budget()` y el mapa de bits de exceso.
	eng::FrameBudgetReport r {};
	if (!r.within_budget() || r.over_budget_flags() != 0u) {
		std::printf("FAIL: informe por defecto deberia caber en presupuesto\n");
		return 1;
	}
	r.blit_report.status = eng::graphics::BlitBudgetStatus::Warning;
	if (r.within_budget() || (r.over_budget_flags() & 1u) == 0u) {
		std::printf("FAIL: Blitter Warning debe marcar exceso bit 0\n");
		return 1;
	}
	r.blit_report.status = eng::graphics::BlitBudgetStatus::Ok;
	r.bus.remaining_slots = -1;
	if (r.within_budget() || (r.over_budget_flags() & 2u) == 0u) {
		std::printf("FAIL: bus sin slots debe marcar exceso bit 1\n");
		return 1;
	}
	r.bus.remaining_slots = 0;
	r.sprites.ok = false;
	if (r.within_budget() || (r.over_budget_flags() & 4u) == 0u) {
		std::printf("FAIL: sprites no ok debe marcar exceso bit 2\n");
		return 1;
	}
	r.sprites.ok = true;
	if (!r.within_budget() || r.over_budget_flags() != 0u) {
		std::printf("FAIL: estado saneado deberia volver a caber\n");
		return 1;
	}
	// BackgroundLayer portable: ventana alineada/parallax y degradación por capacidades.
	eng::BackgroundLayer layer {};
	layer.view_w = 16u;
	layer.view_h = 16u;
	layer.scroll_x = 33;
	layer.parallax_shift = 1u;
	if (layer.effective_scroll_x() != 16 || layer.source_x() != 16u ||
	    layer.source_shift() != 0u) {
		std::printf("FAIL: BackgroundLayer parallax/ventana alineada\n");
		return 1;
	}
	layer.parallax_shift = 0u;
	layer.scroll_x = 35;
	if (layer.source_x() != 32u || layer.source_shift() != 3u) {
		std::printf("FAIL: BackgroundLayer source_x/source_shift\n");
		return 1;
	}
	if (layer.support(eng::EffectCaps {true, true, true, true}) != eng::EffectSupport::Exact ||
	    layer.support(eng::EffectCaps {false, false, false, true}) != eng::EffectSupport::Approximate ||
	    layer.support(eng::EffectCaps {}) != eng::EffectSupport::None) {
		std::printf("FAIL: BackgroundLayer soporte exacto/aproximado/omitido\n");
		return 1;
	}
	// Resolvedor: DPF/playfield propio si hay plano libre; fine scroll si no y es 1:1;
	// fallback CPU si hay framebuffer; omisión si no hay nada.
	alignas(2) static eng::u8 fake_bg[96] {};
	const eng::ChipView<eng::PlaneTag> bg_view {
		eng::Address<eng::MemoryKind::Chip>::from_storage(fake_bg), sizeof(fake_bg)};
	layer.bitmap = eng::Bitmap {eng::graphics::planar_bitmap_view<eng::PlaneTag>(
		bg_view, 48u, 16u, 1u)};
	layer.view_w = 32u;
	layer.view_h = 16u;
	if (!layer.valid()) {
		std::printf("FAIL: BackgroundLayer bitmap valido\n");
		return 1;
	}
	const eng::EffectCaps amiga_caps {true, true, true, true};
	const eng::EffectCaps fb_caps {false, false, false, true};
	layer.parallax_shift = 0u;
	if (eng::resolve_background_layer(layer, amiga_caps, 1u).strategy !=
	    eng::BackgroundStrategy::SplitPlayfield) {
		std::printf("FAIL: BackgroundLayer estrategia SplitPlayfield\n");
		return 1;
	}
	if (eng::resolve_background_layer(layer, amiga_caps, 0u).strategy !=
	    eng::BackgroundStrategy::HardwareFineScroll) {
		std::printf("FAIL: BackgroundLayer estrategia HardwareFineScroll\n");
		return 1;
	}
	const eng::BackgroundPlan cpu = eng::resolve_background_layer(layer, fb_caps, 0u);
	if (cpu.strategy != eng::BackgroundStrategy::CpuBlit || !cpu.approximated) {
		std::printf("FAIL: BackgroundLayer fallback CPU aproximado\n");
		return 1;
	}
	if (eng::resolve_background_layer(layer, eng::EffectCaps {}, 0u).strategy !=
	    eng::BackgroundStrategy::None) {
		std::printf("FAIL: BackgroundLayer omisión segura\n");
		return 1;
	}
	std::printf("OK: juego minimo (Screen + input + present) compila por la fachada.\n");
	return 0;
}
