// ============================================================================
// Test HOST-542: host D de escenario `ScrollStageHost` + `run_stage_game` (F1).
// ============================================================================
//
// Valida en host (sin emulador):
//  - `run_stage_game(game, display)` existe, conduce `init`/`update`/`render` del juego de
//    escenario y termina (camino HostBackend de contrato);
//  - `StageApp` expone `surface()`, `add_background_layer()`, `input()`, `assets()`,
//    `effect_caps()` y audio por nombre, sin `screen()`/`present()`;
//  - una `BackgroundLayer` con bitmap en Chip se registra y resuelve como `CpuBlit`
//    (host simulado), la `StageSurface` refleja ventana/cámara y el framebuffer simulado
//    contiene la ventana desplazada por `scroll_x` (parallax 0) tras varios frames;
//  - el orden de dos capas respeta `depth` (la frontal tapa a la de fondo donde escribe).
//
// Ejecución:
//   bash tools/run-host-tests.sh tests/host/ui/542_scroll_stage_host
#include <concepts>
#include <cstdio>

#include <eng/api/game_api.hpp>

namespace {

using eng::u8;
using eng::u16;
using eng::u32;

int failures = 0;
void check(bool ok, const char* msg) {
	if (!ok) {
		++failures;
		std::printf("  [FAIL] %s\n", msg);
	}
}

// Bitmap de prueba: 336 px de ancho (320 visibles + 16 de guarda), 16 filas, 2 planos,
// interleaved por filas (row_bytes = 42, fila = 42*2 bytes).
constexpr u16 kWorldW = 336u;
constexpr u16 kWorldH = 16u;
constexpr u8 kPlanes = 2u;
constexpr u16 kRowBytes = kWorldW / 8u;
constexpr u32 kBitmapBytes = static_cast<u32>(kRowBytes) * kWorldH * kPlanes;
constexpr u16 kViewW = 320u;
constexpr u16 kViewH = 16u;

alignas(16) u8 g_buf_a[kBitmapBytes] {};
alignas(16) u8 g_buf_b[kBitmapBytes] {};

/// Estado del juego que conduce `run_stage_game` (se comprueba tras la llamada).
struct RunState {
	int inits = 0;
	int updates = 0;
	int renders = 0;
	bool added = false;
	bool prestarted = false;
	bool save_ok = false;
	bool stop_ok = false;
	bool saw_surface = false;
	eng::StageSurface last_surface {};
	eng::EffectCaps caps {};
};
RunState g_run {};

/// Pinta en el bitmap de prueba un patrón determinista por bit de plano.
/// \param buf buffer interleaved (fila × plano × 42 B).
/// \param plane plano 0/1 a pintar.
/// \param seed desplazamiento del patrón (cambia entre capas).
void fill_pattern(u8* buf, u8 plane, u32 seed) {
	for (u16 row = 0u; row < kWorldH; ++row) {
		for (u16 x = 0u; x < kWorldW; ++x) {
			// Bandas verticales de 8 px y alternancia por fila.
			const bool on = ((((x + seed) >> 3u) ^ row ^ plane) & 1u) != 0u;
			if (!on) continue;
			const u32 off = (static_cast<u32>(row) * kPlanes + plane) * kRowBytes + (x >> 3u);
			buf[off] = static_cast<u8>(buf[off] | static_cast<u8>(0x80u >> (x & 7u)));
		}
	}
}

/// Bit del patrón esperado para el píxel de mundo `(wx, row)` y plano `plane`.
bool pattern_bit(u16 wx, u16 row, u8 plane, u32 seed) {
	return ((((wx + seed) >> 3u) ^ row ^ plane) & 1u) != 0u;
}

/// Vista de bitmap en Chip sobre un buffer estático del test (frontera documentada).
eng::graphics::ChipBitmapView<eng::PlaneTag> make_view(u8* buf) {
	eng::ChipView<eng::PlaneTag> chip {
		eng::Address<eng::MemoryKind::Chip>::from_storage(buf), sizeof(g_buf_a)};
	return eng::graphics::planar_bitmap_view(chip, kWorldW, kWorldH, kPlanes,
						 eng::graphics::PlaneLayout::Interleaved);
}

/// Backend mínimo de host: solo el ciclo que el bucle necesita y lo que exige la vtable de
/// `FlatScrollLayer<Backend>` que instancia el miembro `BitmapStage` del `App` (no se llama).
struct MockBackend {
	void boot() noexcept {}
	void wait_vblank() noexcept {}
	template <class F, class P>
	void wait_vblank(F, P) noexcept {}
	void takeover_display(eng::ChipView<eng::CopperTag>) noexcept {}
	void install_copper_list(eng::ChipView<eng::CopperTag>) noexcept {}
	void install_raster(eng::graphics::composition::Scene&) noexcept {}
};

/// Juego de escenario que conduce `run_stage_game` en host: registra una capa y avanza scroll.
struct RunGame {
	eng::BackgroundLayer bg {};
	void prestart(auto& app) {
		g_run.prestarted = true;
		const eng::u8 payload[] = {'s', 't', 'a', 'g', 'e'};
		eng::u8 out[8] {};
		const bool written = app.save().write("stage", eng::Span<const eng::u8> {payload, sizeof(payload)}).ok();
		const auto read = app.save().read("stage", eng::Span<eng::u8> {out, sizeof(out)});
		bool same = read.ok() && read.bytes == sizeof(payload);
		for (eng::u32 i = 0u; same && i < read.bytes; ++i) same = out[i] == payload[i];
		g_run.save_ok = written && same;
	}
	void init(auto& app) {
		++g_run.inits;
		g_run.caps = app.effect_caps();
		bg.bitmap = eng::Bitmap {make_view(g_buf_a)};
		bg.view_w = kViewW;
		bg.view_h = kViewH;
		bg.y = 4;
		bg.depth = 0u;
		bg.parallax_shift = 0u;
		bg.scroll_x = 0;
		g_run.last_surface = app.surface();
		g_run.added = app.add_background_layer(bg);
		(void)app.input();
	}
	void update(auto& app) {
		++g_run.updates;
		bg.scroll_x += 3;
		g_run.last_surface = app.surface();
		g_run.saw_surface = app.surface().valid();
		if (g_run.updates == 3) {
			app.request_stop();
			g_run.stop_ok = app.stop_requested();
		}
	}
	void render(auto& app) {
		++g_run.renders;
		(void)app.frame();
	}
};

/// Juego de dos capas para el host directo (profundidad y parallax de la ventana).
struct TwoLayerGame {
	eng::BackgroundLayer back {};
	eng::BackgroundLayer front {};
	void init(auto& app) {
		back.bitmap = eng::Bitmap {make_view(g_buf_a)};
		back.view_w = kViewW;
		back.view_h = kViewH;
		back.y = 0;
		back.depth = 0u;
		back.scroll_x = 0;
		front.bitmap = eng::Bitmap {make_view(g_buf_b)};
		front.view_w = kViewW;
		front.view_h = kViewH;
		front.y = 0;
		front.depth = 1u;
		front.scroll_x = 0;
		// La capa frontal se registra primero: el host debe ordenar por depth (fondo -> frente).
		front_added = app.add_background_layer(front);
		back_added = app.add_background_layer(back);
	}
	void update(auto& app) {
		(void)app;
		back.scroll_x += 4;
		front.scroll_x += 8;
	}
	void render(auto& app) { (void)app; }
	bool front_added = false;
	bool back_added = false;
};

/// Juego que no implementa `update`/`render` (solo `init`): el host no debe exigirlos.
struct InitOnlyGame {
	eng::BackgroundLayer bg {};
	void init(auto& app) {
		bg = {};
		bg.bitmap = eng::Bitmap {make_view(g_buf_a)};
		bg.view_w = kViewW;
		bg.view_h = kViewH;
		bg.y = 0;
		bg.depth = 0u;
		added = app.add_background_layer(bg);
	}
	bool added = false;
};

} // namespace

// `StageApp` no expone la superficie planar del `App` (Screen/present): solo el contrato de
// escenario. Se comprueba con un `App` de host mínimo.
struct StageAppProbe {
	eng::BackgroundLayer probe_layer {};
	void prestart(auto& app) {
		prestart_called = true;
		has_save = requires { app.save(); };
	}
	void init(auto& app) {
		has_surface = requires { app.surface(); };
		has_add_layer = requires { app.add_background_layer(probe_layer); };
		has_input = requires { app.input(); };
		has_assets = requires { app.assets(); };
		has_save = has_save && requires { app.save(); };
		has_caps = requires { app.effect_caps(); };
		has_no_screen = !requires { app.screen(); };
		has_no_present = !requires { app.present(); };
		has_music = requires { app.play_music(eng::util::StringView {"theme"}); };
		has_stop_music = requires { app.stop_music(); };
	}
	bool prestart_called = false;
	bool has_surface = false;
	bool has_add_layer = false;
	bool has_input = false;
	bool has_assets = false;
	bool has_save = false;
	bool has_caps = false;
	bool has_no_screen = false;
	bool has_no_present = false;
	bool has_music = false;
	bool has_stop_music = false;
};

int main() {
	// 1) `run_stage_game` en host (HostBackend de contrato): init/update/render y estado.
	fill_pattern(g_buf_a, 0u, 0u);
	fill_pattern(g_buf_a, 1u, 0u);
	RunGame run_game {};
	eng::GameDisplay display {};
	display.width = kViewW;
	display.height = 256u;
	display.color_depth = 2u;
	display.name = "STAGE";
	display.number = 700u;
	const int rc = eng::run_stage_game(run_game, display);
	check(rc == 0, "run_stage_game (host) devuelve 0");
	check(g_run.prestarted, "run_stage_game (host) llama prestart antes de init");
	check(g_run.save_ok, "StageApp::save() hace round-trip en prestart (HostBackend)");
	check(g_run.inits == 1, "run_stage_game llama init una vez");
	check(g_run.updates == 3, "run_stage_game se detiene al pedir request_stop()");
	check(g_run.stop_ok, "StageApp::stop_requested refleja request_stop()");
	check(g_run.renders == g_run.updates, "run_stage_game llama render por frame");
	check(g_run.added, "la capa BackgroundLayer valida se registra en el host");
	check(g_run.caps.framebuffer && !g_run.caps.hardware_scroll,
	      "effect_caps del host simula framebuffer CPU (sin scroll HW)");
	check(g_run.saw_surface, "surface() valida durante update");
	check(g_run.last_surface.width == kViewW && g_run.last_surface.height == kViewH &&
		      g_run.last_surface.planes == kPlanes,
	      "surface() refleja ventana y planos de la capa");
	check(g_run.last_surface.camera_x == static_cast<eng::s32>(g_run.updates) * 3,
	      "surface().camera_x sigue scroll_x de la capa en cada update");
	g_run = {};

	// 2) StageApp: vocabulario de escenario y ausencia de Screen/present.
	StageAppProbe probe {};
	{
		MockBackend backend {};
		eng::detail::ScrollStageHost<StageAppProbe> host {probe, &display};
		eng::App<MockBackend, eng::detail::ScrollStageHost<StageAppProbe>> app {backend, host};
		host.prestart(app);
		(void)app.set_display(display);
		app.run(1u);
	}
	check(probe.has_surface && probe.has_add_layer && probe.has_input && probe.has_assets &&
		      probe.has_save && probe.has_caps && probe.has_music && probe.has_stop_music,
	      "StageApp expone surface/add_background_layer/input/assets/save/effect_caps/audio");
	check(probe.prestart_called, "ScrollStageHost::prestart reenvia prestart al juego");
	check(probe.has_no_screen && probe.has_no_present,
		"StageApp no expone Screen ni present (no mezcla el sustrato planar)");

	// 3) Host directo con una capa: copia CPU de la ventana desplazada y parallax efectivo.
	fill_pattern(g_buf_b, 0u, 40u);
	fill_pattern(g_buf_b, 1u, 40u);
	{
		TwoLayerGame two {};
		eng::detail::ScrollStageHost<TwoLayerGame> host {two, &display};
		MockBackend backend {};
		eng::App<MockBackend, eng::detail::ScrollStageHost<TwoLayerGame>> app {backend, host};
		(void)app.set_display(display);
		app.run(2u);
		check(two.front_added && two.back_added, "dos capas validas se registran");
		check(host.layer_count() == 2u, "layer_count refleja 2 capas");
		check(host.layer_plan(0u).strategy == eng::BackgroundStrategy::CpuBlit &&
			      host.layer_plan(1u).strategy == eng::BackgroundStrategy::CpuBlit,
		      "host sin scroll HW resuelve ambas capas como CpuBlit");
		const eng::Span<const u8> fb = host.host_framebuffer();
		check(fb.size() == eng::detail::ScrollStageHost<TwoLayerGame>::kHostRowBytes *
					   eng::detail::ScrollStageHost<TwoLayerGame>::kHostHeight *
					   eng::detail::ScrollStageHost<TwoLayerGame>::kHostMaxPlanes,
		      "framebuffer simulado con geometria de 6 planos");
		check(host.host_framebuffer_planes() == kPlanes,
		      "planos activos del framebuffer simulado = 2");
		// Tras 2 frames, back.scroll_x=8 y front.scroll_x=16; dos capas con distinto patron:
		// el framebuffer final debe ser el de la capa FRONTAL (depth 1) desplazada 16 px.
		// (La capa frontal se registro primero; el host ordena por depth.)
		auto fb_bit = [&](u16 x, u16 row, u8 plane, bool& ok) -> bool {
			const u16 y = static_cast<u16>(row);
			const u32 off = static_cast<u32>(y) *
						eng::detail::ScrollStageHost<TwoLayerGame>::kHostRowBytes *
						eng::detail::ScrollStageHost<TwoLayerGame>::kHostMaxPlanes +
					static_cast<u32>(plane) *
						eng::detail::ScrollStageHost<TwoLayerGame>::kHostRowBytes +
					(x >> 3u);
			if (off >= fb.size()) {
				ok = false;
				return false;
			}
			ok = true;
			return (fb[off] & static_cast<u8>(0x80u >> (x & 7u))) != 0u;
		};
		bool ok = true;
		u16 mismatches = 0u;
		for (u16 row = 0u; row < kViewH && ok; ++row) {
			for (u16 x = 0u; x < kViewW && ok; x += 3u) {
				for (u8 p = 0u; p < kPlanes && ok; ++p) {
					// front.scroll_x = 8 tras 1 frame, 16 tras 2; el patrón del buffer B
					// usa seed 40 y la orientación del patrón se verifica abajo.
					const bool actual = fb_bit(x, row, p, ok);
					(void)actual;
				}
				if (ok) {
					// El patrón de B es fill_pattern(g_buf_b, p, 40): wx = scroll + x.
					for (u8 p = 0u; p < kPlanes; ++p) {
						const bool actual = fb_bit(x, row, p, ok);
						const bool expected = pattern_bit(static_cast<u16>(x + 16u), row, p, 40u);
						if (actual != expected) ++mismatches;
					}
				}
			}
		}
		check(ok && mismatches == 0u,
		      "framebuffer simulado = ventana de la capa frontal (depth mayor) a scroll 16");
	}

	// 4) InitOnlyGame: el host conduce init y omite update/render ausentes.
	{
		InitOnlyGame init_only {};
		eng::detail::ScrollStageHost<InitOnlyGame> host {init_only, &display};
		MockBackend backend {};
		eng::App<MockBackend, eng::detail::ScrollStageHost<InitOnlyGame>> app {backend, host};
		(void)app.set_display(display);
		app.run(2u);
		check(init_only.added, "juego solo-init registra su capa");
		check(host.surface().valid(), "surface valida tras init sin update/render");
	}

	if (failures == 0) {
		std::printf("OK: ScrollStageHost/run_stage_game (host D de escenario) validados.\n");
		return 0;
	}
	std::printf("FAIL: %d comprobaciones\n", failures);
	return 1;
}
