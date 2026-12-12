// Lanzar:
//   Depurar   : bash ./tools/build/build-demo.sh demos/techniques/amiga/blitter/086_bob_objects --debug   && bash ./tools/run/run-demo.sh demos/techniques/amiga/blitter/086_bob_objects --keep-running
//   Optimizada: bash ./tools/build/build-demo.sh demos/techniques/amiga/blitter/086_bob_objects --release && bash ./tools/run/run-demo.sh demos/techniques/amiga/blitter/086_bob_objects --keep-running

// ============================================================================
// Demo 086: objetos de bitmap (BOB) por Blitter + copper de escena orquestado.
// ============================================================================
//
// Gate visual del camino de **BOB** del sistema de objetos
// (`docs/engine/architecture/OBJECT_SYSTEM.md`) y de cómo se gestiona, A NIVEL DE ESCENA,
// el copper que necesita cada objeto:
//
//   - el **cielo** es un degradado **continuo por línea de raster** (256 intenciones
//     `PaletteLine`), aportado por la escena;
//   - cada **BOB declara sus necesidades de Copper** ancladas a su Y (un degradado de su
//     color a lo largo de sus filas) y `actor_add_copper` las pasa al `copper::Plan` con su
//     prioridad `(superficie, z)`. El objeto no escribe registros: describe.
//
// Los BOB se dibujan y borran con el Blitter vía la capa de actores (`actor_emit` +
// `bob.hpp` + `FramePlan`), con tres políticas: cookie-cut con máscara + borrado por caja,
// OR aditivo + borrado por caja, y opaco + save-under. Todos con desplazamiento fino.
//
// **Coste y configuración.** El cielo (256 intenciones) es **constante**: se construye una
// vez y, con `K_086_STATIC_COPPER=1` (por defecto), no se re-emite la lista cada frame, así
// la demo corre a **~50 fps (1 campo/frame)**. Las necesidades de Copper **por objeto**
// (dinámicas, ancladas a la Y) se activan con `K_086_STATIC_COPPER=0`, que exige
// re-materializar el plan cada frame y baja el framerate (referencia visual, no 50 fps).
//
// El número de BOBs es configurable (`-DK_086_BOBS=n`, 1..16; por defecto 3): la rejilla es
// 4x4 celdas de 80x64 (los recorridos no se salen de su celda, requisito de las políticas
// de borrado) y el presupuesto de intenciones del Plan (320) da `256 + 4n <= 320` -> n<=16.
//
// Build/run:
//   bash ./tools/build/build-demo.sh demos/techniques/amiga/blitter/086_bob_objects --debug
//   EXTRA_DEFINES="-DK_086_BOBS=8 -DK_086_STATIC_COPPER=0" bash ./tools/build/build-demo.sh demos/techniques/amiga/blitter/086_bob_objects --debug
//   bash ./tools/run/run-demo.sh demos/techniques/amiga/blitter/086_bob_objects

#include <eng/api/api.hpp>          // fachada: escena, actores, dibujo, paleta, run_status
#include <eng/api/game.hpp>         // App/Screen + servicios (Blitter/copper)
#include <eng/core/math/sinetable.hpp>
#include <eng/core/util/color.hpp>
#include <eng/debug/hud.hpp>        // HudFpsWindow (fps10 por contador)
#include <eng/debug/peripheral.hpp> // contadores (telemetria de memoria)
#include <eng/debug/prof.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/intent_queue.hpp>
#include <eng/os/intent_done.hpp>
#include <eng/os/port.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/scene/layer.hpp>

#include <exec/execbase.h>
#include <proto/exec.h>

#include "support/gcc8_c_support.h"

struct ExecBase* SysBase = nullptr;

// El bloque de profiling (`eng::debug::g_eng_prof`) lo define el engine como
// `inline volatile` en prof.hpp: no hay que definirlo aquí.

extern "C" {
__attribute__((used)) volatile eng::debug::RunStatus g_eng_run_status {
	eng::debug::run_status_magic,
	eng::debug::run_status_version,
	static_cast<eng::u16>(eng::debug::RunState::Cold),
	0,
	0,
};
}

#ifndef K_086_BOBS
#define K_086_BOBS 3
#endif
// Bandas del cielo: 0 = una intención por línea (degradado continuo, caro: ver README).
#ifndef K_086_SKY_BANDS
#define K_086_SKY_BANDS 256
#endif
// 1 = desactivar la parte DINAMICA del copper (cielo + necesidades de objeto +
// materialize) para aislar su coste. Solo diagnostico.
#ifndef K_086_STATIC_COPPER
#define K_086_STATIC_COPPER 1
#endif
// 1 = camino del **PLANNER** para los BOB: `scene::DrawLayer` + `DrawQueue` +
// `SpritePlanExecutor` (mismo `FramePlan` que el camino de actores) + completaciones
// `Msg IntentDone`. 0 = camino de actores (por defecto). Mismo trabajo de Blitter; sirve
// para medir que el bucle de intencion no anade ciclos.
#ifndef K_086_PLANNER
#define K_086_PLANNER 0
#endif

namespace {

namespace scene = eng::scene;
namespace graphics = eng::graphics;

/// Secciones medidas con `eng::debug::g_eng_prof` (ver tools/debug/profile.mjs).
enum {
	kProfActors = 0, // colocacion + actor_emit (jobs al plan de blits)
	kProfBlits = 1,  // execute_frame_plan (Blitter, con sus esperas)
	kProfCopper = 2, // build_frame completo (el Plan)
	kProfStatic = 3, // build_frame: begin_frame + display + paleta
	kProfSky = 4,    // build_frame: bucle de intenciones del cielo
	kProfObjCopper = 5, // build_frame: necesidades de copper de los objetos
	kProfMaterialize = 6, // build_frame: ordenar y emitir
	kProfCalib = 10,      // bucle conocido: ciclos por iteracion (calibracion de la CPU)
	/// Ciclo COMPLETO del bucle del engine (update+wait_vblank+render) medido dentro de
	/// `render`: la diferencia con la suma de secciones de `update` es el tiempo de
	/// `wait_vblank` (frames perdidos incluidos). Con el bucle de polling, si `update` no
	/// cabe en un frame, el `wait_vblank` llega despues del VBlank y pierde frames enteros.
	kProfLoop = 11,
	kProfCount = 13,
};

// Geometría: 320x256 lowres, 4 planos (16 colores), planos contiguos.
constexpr eng::u16 kWidth = 320;
constexpr eng::u16 kHeight = 256;
constexpr eng::u8  kPlanes = 4;
constexpr eng::u16 kBytesPerRow = kWidth / 8u;             // 40
constexpr eng::u32 kPlaneBytes = static_cast<eng::u32>(kBytesPerRow) * kHeight;
constexpr eng::u32 kBitplaneBytes = kPlaneBytes * kPlanes;
constexpr eng::u16 kFirstLine = 0x2cu;

// Rejilla de BOBs: 4 columnas x 2 filas; el objeto se mueve solo dentro de su celda.
constexpr eng::u8  kBobCount = K_086_BOBS;
constexpr eng::u16 kPlanCount = kBobCount > 0u ? kBobCount : 1u;
constexpr eng::u16 kSkyBands = K_086_SKY_BANDS;
constexpr eng::u8  kCols = 4u;
constexpr eng::u16 kCellW = 80u;
constexpr eng::u16 kCellH = 128u;

// Objeto: disco 32x32 de 3 planos (indices 1..4 -> COLOR01..COLOR04) + mascara. Cada
// OBJETO usa su PROPIO indice de color, para que sus intenciones de copper no colisionen
// con las de otro objeto aunque compartan lineas de raster (el Plan, si colisionan,
// resolveria por prioridad y se veria el color del ganador en los dos).
constexpr eng::u16 kObjW = 32, kObjH = 32, kObjPlanes = 3;
constexpr eng::u8  kObjVariants = 4u;                     // indices 1..4
constexpr eng::u32 kObjRow = ((kObjW / 16u) + 1u) * 2u;   // 6 (base + guarda)
constexpr eng::u32 kObjPlane = kObjH * kObjRow;           // 192
constexpr eng::u32 kObjData = kObjPlane * kObjPlanes;     // 576
constexpr eng::u32 kObjMask = kObjPlane;                  // 192 (1 plano)
constexpr eng::u32 kObjStride = kObjData + kObjMask;      // 768
constexpr eng::u32 kSheetBytes = kObjStride * kObjVariants;
constexpr eng::u32 kSaveWords = kObjPlanes * 3u * kObjH;  // 288: 3 palabras x 32 filas x 3 planos

constexpr eng::u8 kObjPolicies = 3u;
constexpr eng::u8 kObjCopperSteps = 4u;   // pasos de degradado de copper por objeto

// Paleta base: fondo + colores de los tres objetos (COLOR01..). El cielo reescribe
// COLOR00 por línea; cada objeto reescribe COLOR01.. con su degradado. Los indices 5..7
// son del **fondo estructurado** (suelo/montanas/sol, pintado en el bitmap al init): el
// copper no los toca, asi que se ven estables en toda la pantalla (regla 25).
constexpr eng::Palette32 kPalette {{
	0x013, 0xf00, 0x0f0, 0xff0, 0x333, 0x140, 0x642, 0xf70,
	0x333, 0x333, 0x333, 0x333, 0x333, 0x333, 0x333, 0x333,
	0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
	0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
}};

// Claves del cielo (RGB444) para interpolar un valor por línea.
constexpr eng::u8 kSkyKeys = 8u;
constexpr eng::u16 kSky[kSkyKeys] = {
	0x003, 0x005, 0x108, 0x50c, 0xb06, 0xf20, 0xf50, 0x203,
};

constexpr eng::SineTable<64, 64> kSin {};

/// Sumidero del bucle de calibracion (evita que el compilador lo elimine).
volatile eng::u32 g_calib_sink = 0;

/// Relleno del gradiente del cielo: un valor RGB444 por linea interpolando las
/// `kSkyKeys` claves. Resuelto en compilacion (`constexpr`): antes se recalculaba en cada
/// frame (~166k ciclos/frame medidos, seccion `sky`) aunque el degradado es constante.
/// Usa `eng::util::lerp444` (misma interpolacion por nibble, probada en HOST-094).
constexpr eng::u16 make_sky_entry(eng::u16 l) {
	const eng::u16 seg = static_cast<eng::u16>(256u / (kSkyKeys - 1u));
	eng::u16 k = static_cast<eng::u16>(l / seg);
	if (k >= kSkyKeys - 1u) {
		k = static_cast<eng::u16>(kSkyKeys - 2u);
	}
	return eng::util::lerp444(kSky[k], kSky[k + 1u], static_cast<eng::u16>(l % seg), seg);
}

struct SkyGradient {
	eng::u16 v[256] {};
	constexpr SkyGradient() {
		for (eng::u16 l = 0; l < 256u; ++l) {
			v[l] = make_sky_entry(l);
		}
	}
};
constexpr SkyGradient kSkyTable {};

/// Intenciones del cielo, resueltas en compilacion: `K_086_SKY_BANDS` intenciones
/// `PaletteLine` (una por banda; con 256, una por linea). Antes se construia cada
/// intencion en el bucle del frame y se llamaba `m_plan.add(sky)` una a una (~166k
/// ciclos/frame medidos, seccion `sky`); ahora solo se copian en bloque.
struct SkyIntents {
	static constexpr eng::u16 max_bands = 256u;
	graphics::CopperIntent v[max_bands] {};
	constexpr SkyIntents() {
		for (eng::u16 b = 0; b < kSkyBands; ++b) {
			const eng::u16 line = static_cast<eng::u16>(b * (256u / kSkyBands));
			graphics::CopperIntent it {};
			it.kind = graphics::CopperIntentKind::PaletteLine;
			it.top = static_cast<eng::u16>(kFirstLine + line);
			it.bottom = it.top;
			it.first = 0u; // COLOR00
			it.count = 1u;
			it.colors = eng::PaletteWords {&kSkyTable.v[line], 1u};
			v[b] = it;
		}
	}
};
constexpr SkyIntents kSkyIntents {};

// Gradiente del cielo (256 líneas) y paletas/intenciones por objeto.
// `g_obj_pal[i][s + 1]` es el color del paso `s`: la vista de `colors` debe cubrir el
// índice `first` (COLOR01), así que se pasa `{&pal[s], 2}` — con tamaño 1 el scheduler
// recortaría `count` a 0 y el objeto no escribiría nada.
eng::u16 g_obj_pal[kBobCount > 0u ? kBobCount : 1u][kObjCopperSteps][kObjVariants + 1u] {};
graphics::CopperIntent g_obj_needs[kBobCount > 0u ? kBobCount : 1u][kObjCopperSteps] {};

/// Arcoíris de 4 pasos para el degradado que pide cada objeto (evidente a la vista).
constexpr eng::u16 kObjRainbow[kObjCopperSteps] = {0x00f, 0x0f0, 0xf00, 0xff0};

struct BobObjectsDemo {
	void init(auto& app) {
		eng::debug::mark_init_started(g_eng_run_status);
		ENG_PROF_INIT(kProfCount);
		m_bitmap = app.device().memory_manager().chip().template reserve<eng::PlaneTag>(kBitplaneBytes, 16);
		m_sheet = app.device().memory_manager().chip().template reserve<eng::BobTag>(kSheetBytes, 16);
		m_save = app.device().memory_manager().chip().template reserve<eng::BobTag>(kSaveWords * 2u, 16);
		if (!m_bitmap.valid() || !m_sheet.valid() || !m_save.valid()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008602u);
			return;
		}
		app.device().blitter_clear(m_bitmap.view, kPlanes, kBytesPerRow, kPlaneBytes, kWidth, kHeight, true);
		draw_background();
		build_sheet();
		if (!add_actors()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008603u);
			return;
		}
		// El plan reserva su doble buffer de copperlist; `first_line` es el arranque del
		// display, para ordenar las intenciones relativas a él (cruce de 256 líneas).
		if (!m_plan.begin(app.device().memory_manager(), {4096u, kFirstLine})) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008604u);
			return;
		}
#if K_086_PLANNER
		// El ejecutor y la cola son PERSISTENTES (recuerdan el rectángulo previo por objeto: sin
		// esto no se borra la posición anterior y quedan estelas). Se ligan una vez, ya reservada
		// la memoria (el buffer de save-under).
		m_exec.bind(m_blits, m_target,
			    eng::Span<eng::u16> {reinterpret_cast<eng::u16*>(m_save.view.data()), kSaveWords},
			    3u, kObjH);
#if K_086_STATIC_COPPER == 0
		// Copper por OBJETO desde la intención: el ejecutor ancla las `DrawIntent::copper` a la Y
		// de cada BOB directamente en `m_plan` durante el `emit` del frame. Requiere re-emitir la
		// lista cada frame (`K_086_STATIC_COPPER=0`): por eso solo se liga en ese modo.
		m_exec.bind_copper(m_plan, kFirstLine);
#endif
		m_queue.bind(m_exec);
		m_queue.bind_done(eng::os::IntentDonePoster<32u> {&m_port});
#endif
		if (!build_frame()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008605u);
			return;
		}
		app.device().takeover_copper(m_plan);
		// Telemetria (regla 25): fps10 y self-check de MEMORIA de los BOB (contadores).
		eng::debug::DebugPeripheral::counter_name(0u, reinterpret_cast<eng::u32>("fps10"));
		eng::debug::DebugPeripheral::counter_name(1u, reinterpret_cast<eng::u32>("bob_ok"));
		eng::debug::DebugPeripheral::counter_name(2u, reinterpret_cast<eng::u32>("bob_bad"));
		m_fps_win.reset(app.frame(), eng::debug::prof_clock());
		eng::debug::mark_ready(g_eng_run_status,
				       (static_cast<eng::u32>(kBobCount) << 8u) |
					       static_cast<eng::u32>(m_plan.intent_count() & 0xffu));
		ENG_PROF_BEGIN(kProfLoop);
	}

	void update(auto& app) {
		// CALIBRACION: bucle de coste conocido. `profile.mjs` dara ciclos/frame con 1.0
		// llamadas/frame; dividiendo entre 1000 salen los ciclos por iteracion y, con las
		// ~4 instrucciones del bucle, la velocidad efectiva del CPU en este contexto (con
		// el DMA de bitplanes activo). Es lo que permite interpretar las demas secciones.
		ENG_PROF_BEGIN(kProfCalib);
		{
			eng::u32 acc = 0;
			for (eng::u32 i = 0; i < 1000u; ++i) {
				acc = static_cast<eng::u32>(acc + i);
			}
			g_calib_sink = acc;
		}
		ENG_PROF_END(kProfCalib);
		ENG_PROF_FRAME();
		ENG_PROF_BEGIN(kProfActors);
		const eng::u16 t = static_cast<eng::u16>(app.frame());

		m_blits.clear();
		m_blits.set_blit_budget_limits({8192u, 16384u, 32u, 64u});
		eng::u16 emitted = 0;
#if K_086_PLANNER && K_086_STATIC_COPPER == 0
		// Copper **dinámico** con planner: la parte previa (begin_frame + static + cielo) va ANTES
		// del emit, porque el ejecutor escribe el copper por objeto en `m_plan` durante `emit`.
		build_frame_pre();
#endif
#if K_086_PLANNER
		// Camino del PLANNER: la forma de cada BOB esta en la capa (setup); el frame solo
		// mueve posiciones, y `emit` + `flush` compilan al MISMO `FramePlan`. Las
		// completaciones llegan como `Msg IntentDone` al puerto.
		for (eng::u8 i = 0; i < kBobCount; ++i) {
			const eng::u16 col = static_cast<eng::u16>(i % kCols);
			const eng::u16 row = static_cast<eng::u16>(i / kCols);
			const eng::s16 cx = static_cast<eng::s16>(col * kCellW + kCellW / 2u);
			const eng::s16 cy = static_cast<eng::s16>(row * kCellH + kCellH / 2u);
			const eng::u8 ph = static_cast<eng::u8>((i * 7u + t) & 63u);
			m_layer.move(i, static_cast<eng::s16>(cx + kSin[ph] * 18 / 64),
				     static_cast<eng::s16>(
					     cy +
					     kSin[static_cast<eng::u8>((ph + 21u) & 63u)] * 12 / 64));
		}
		const eng::u16 emitted_count = m_layer.emit(m_queue);
		m_queue.flush();
		emitted = emitted_count;
#else
		// Camino de ACTORES (por defecto).
		for (eng::u8 i = 0; i < kBobCount; ++i) {
			auto a = m_actors.get(m_ids[i]);
			if (!a.valid()) {
				continue;
			}
			const eng::u16 col = static_cast<eng::u16>(i % kCols);
			const eng::u16 row = static_cast<eng::u16>(i / kCols);
			const eng::s16 cx = static_cast<eng::s16>(col * kCellW + kCellW / 2u);
			const eng::s16 cy = static_cast<eng::s16>(row * kCellH + kCellH / 2u);
			// Ritmo por objeto (i par/impar a distinta velocidad): trayectorias mas variadas.
			const eng::u8 ph = static_cast<eng::u8>(
				(i * 7u + t * static_cast<eng::u16>(1u + (i & 1u))) & 63u);
			a->desc.x = static_cast<eng::s16>(cx + kSin[ph] * 18 / 64);
			a->desc.y = static_cast<eng::s16>(cy + kSin[static_cast<eng::u8>((ph + 21u) & 63u)] * 12 / 64);
		}

		scene::ActorEmitContext ctx {};
		ctx.targets = {&m_target, 1u};
		ctx.clip = graphics::DirtyRect {0, 0, static_cast<eng::s16>(kWidth),
						static_cast<eng::s16>(kHeight)};
		ctx.buffer = 0u;
		for (eng::u8 i = 0; i < kBobCount; ++i) {
			auto a = m_actors.get(m_ids[i]);
			if (!a.valid()) {
				continue;
			}
			if (scene::actor_emit(m_blits, *a, ctx) == scene::ActorEmitStatus::Ok) {
				++emitted;
			}
		}
#endif
		ENG_PROF_END(kProfActors);
		ENG_PROF_BEGIN(kProfBlits);
		if (!app.device().execute_frame_plan(m_blits)) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008606u);
			return;
		}
		ENG_PROF_END(kProfBlits);
		// **Self-check de memoria** (regla 25, evidencia sin depender del video): el pixel
		// central de cada BOB debe llevar su indice de variante (o un superconjunto de bits
		// con la politica aditiva sobre fondo claro). Acumula ok/bad por contador.
		for (eng::u8 i = 0u; i < kBobCount; ++i) {
			auto a = m_actors.get(m_ids[i]);
			if (!a.valid()) {
				continue;
			}
			const eng::u8 expected = static_cast<eng::u8>((i % kObjVariants) + 1u);
			const eng::u8 c = sample_pixel(
				static_cast<eng::u16>(a->desc.x + 16),
				static_cast<eng::u16>(a->desc.y + 16));
			if ((c & expected) == expected) {
				++m_bob_ok;
			} else {
				++m_bob_bad;
			}
		}
		eng::debug::DebugPeripheral::counter_value(1u, m_bob_ok);
		eng::debug::DebugPeripheral::counter_value(2u, m_bob_bad);
		ENG_PROF_BEGIN(kProfCopper);
#if K_086_STATIC_COPPER == 0
#if K_086_PLANNER
		// Solo el `finish` (materialize + end_frame): la parte previa y el copper por objeto ya se
		// emitieron antes/durante el `emit` del planner.
		if (!build_frame_finish()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008607u);
			return;
		}
#else
		if (!build_frame()) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008607u);
			return;
		}
#endif
#endif
		ENG_PROF_END(kProfCopper);
		// detail = nº de intenciones del plan (16 bits altos) | BOBs emitidos (8 bits
		// medios) | BOBs configurados (8 bits bajos). El conteo de intenciones permite
		// interpretar `emit` (ciclos por intención) sin sondas extra.
		g_eng_run_status.detail = (static_cast<eng::u32>(m_plan.intent_count() & 0xffffu) << 16u) |
					  (static_cast<eng::u32>(emitted) << 8u) |
					  static_cast<eng::u32>(kBobCount);
	}

	void render(auto& app) {
		// Publica la lista del frame (swap de COP1LC) tras VBlank, como manda el contrato.
		app.device().commit_copper(m_plan);
		eng::debug::probe_when_ready(g_eng_run_status, app.frame());
		// fps10 por contador (ventana de 1 s; medida sin depender del video).
		eng::u32 fps10 = 0u;
		if (m_fps_win.update(app.frame(), eng::debug::prof_clock(), fps10)) {
			eng::debug::DebugPeripheral::counter_value(0u, fps10);
		}
		// `loop` mide el ciclo completo (update+wait_vblank+render) entre dos renders: la
		// diferencia con la suma de secciones de `update` es el tiempo de `wait_vblank`.
		ENG_PROF_END(kProfLoop);
		ENG_PROF_BEGIN(kProfLoop);
	}

private:
	/// Pixel del **fondo** en el bitmap (CPU, planos contiguos): pinta `color` (índice
	/// lógico) en (x, y). Solo se usa al init (fondo estático): no toca el coste del frame.
	void put_bg(eng::u16 x, eng::u16 y, eng::u8 color) {
		eng::u8* const base = m_bitmap.view.data();
		const eng::u32 row = static_cast<eng::u32>(y) * kBytesPerRow + (x >> 3u);
		const eng::u8 bit = static_cast<eng::u8>(0x80u >> (x & 7u));
		for (eng::u8 p = 0u; p < kPlanes; ++p) {
			eng::u8* px = base + static_cast<eng::u32>(p) * kPlaneBytes + row;
			if ((color & (1u << p)) != 0u) {
				*px = static_cast<eng::u8>(*px | bit);
			} else {
				*px = static_cast<eng::u8>(*px & static_cast<eng::u8>(~bit));
			}
		}
	}

	/// **Fondo estructurado** (regla 25): suelo, tres montañas, sol y árboles, en los
	/// índices 5/6/7 (estables: el copper solo reescribe COLOR00 y COLOR01..04). Se pinta
	/// UNA vez al init; los BOB pasan por delante y el fondo se restaura por su política.
	void draw_background() {
		// Suelo (índice 5) con línea de horizonte (6).
		for (eng::u16 y = 161u; y < kHeight; ++y) {
			for (eng::u16 x = 0u; x < kWidth; ++x) {
				put_bg(x, y, 5u);
			}
		}
		for (eng::u16 x = 0u; x < kWidth; ++x) {
			put_bg(x, 160u, 6u);
		}
		// Sol: disco r=20 en (270, 46), semicuerdas resueltas en compilación.
		struct SunHalf {
			eng::s16 v[41] {};
			constexpr SunHalf() {
				for (eng::s16 dy = -20; dy <= 20; ++dy) {
					eng::s16 hw = 0;
					while ((hw + 1) * (hw + 1) + dy * dy <= 400) {
						++hw;
					}
					v[dy + 20] = hw;
				}
			}
		};
		constexpr SunHalf kSun {};
		for (eng::s16 dy = -20; dy <= 20; ++dy) {
			const eng::s16 hw = kSun.v[dy + 20];
			for (eng::s16 dx = -hw; dx <= hw; ++dx) {
				put_bg(static_cast<eng::u16>(270 + dx),
				       static_cast<eng::u16>(46 + dy), 7u);
			}
		}
		// Tres montañas (triángulos con pendiente ~5/8).
		const eng::s16 peaks[3][2] = {{48, 112}, {156, 92}, {266, 118}};
		for (eng::u8 m = 0u; m < 3u; ++m) {
			const eng::s16 px = peaks[m][0];
			const eng::s16 py = peaks[m][1];
			for (eng::s16 y = py; y < 161; ++y) {
				const eng::s16 hw = static_cast<eng::s16>((y - py) * 5 / 8);
				for (eng::s16 dx = -hw; dx <= hw; ++dx) {
					const eng::s16 x = static_cast<eng::s16>(px + dx);
					if (x >= 0 && x < static_cast<eng::s16>(kWidth)) {
						put_bg(static_cast<eng::u16>(x),
						       static_cast<eng::u16>(y), 6u);
					}
				}
			}
		}
		// Árboles: cinco barras verticales sobre el horizonte (índice 6).
		const eng::u16 tx[5] = {24u, 92u, 168u, 236u, 296u};
		for (eng::u8 i = 0u; i < 5u; ++i) {
			for (eng::u16 y = 146u; y < 176u; ++y) {
				for (eng::u16 x = tx[i]; x < static_cast<eng::u16>(tx[i] + 6u);
				     ++x) {
					put_bg(x, y, 6u);
				}
			}
		}
	}

	/// Índice de color del píxel `(x, y)` del bitmap (planos contiguos, big-endian).
	[[nodiscard]] eng::u8 sample_pixel(eng::u16 x, eng::u16 y) const {
		const eng::u8* const base = m_bitmap.view.data();
		const eng::u32 row = static_cast<eng::u32>(y) * kBytesPerRow + (x >> 4u) * 2u;
		const eng::u16 bit = static_cast<eng::u16>(0x8000u >> (x & 15u));
		eng::u8 c = 0u;
		for (eng::u8 p = 0u; p < kPlanes; ++p) {
			const eng::u8* const pw =
				base + static_cast<eng::u32>(p) * kPlaneBytes + row;
			const eng::u16 w = static_cast<eng::u16>(
				(static_cast<eng::u16>(pw[0]) << 8u) | pw[1]);
			if ((w & bit) != 0u) {
				c = static_cast<eng::u8>(c | (1u << p));
			}
		}
		return c;
	}

	void build_sheet() {
		eng::u8* sheet = m_sheet.view.data();
		for (eng::u32 i = 0; i < kSheetBytes; ++i) {
			sheet[i] = 0u;
		}
		const auto put = [&](eng::u32 plane_off, eng::u32 row_bytes, eng::u16 x, eng::u16 y) {
			const eng::u32 row = plane_off + static_cast<eng::u32>(y) * row_bytes;
			sheet[row + (x >> 3u)] = static_cast<eng::u8>(sheet[row + (x >> 3u)] |
								      (0x80u >> (x & 7u)));
		};
		for (eng::u8 v = 0; v < kObjVariants; ++v) {
			const eng::u8 index = static_cast<eng::u8>(v + 1u); // COLOR01..COLOR04
			const eng::u32 base = static_cast<eng::u32>(v) * kObjStride;
			for (eng::s16 dy = -16; dy < 16; ++dy) {
				for (eng::s16 dx = -16; dx < 16; ++dx) {
					const eng::s16 d2 = static_cast<eng::s16>(dx * dx + dy * dy);
					if (d2 > 14 * 14) {
						continue;
					}
					const eng::u16 x = static_cast<eng::u16>(dx + 16);
					const eng::u16 y = static_cast<eng::u16>(dy + 16);
					put(base + kObjData, kObjRow, x, y); // máscara (cookie-cut)
					for (eng::u8 p = 0; p < kObjPlanes; ++p) {
						if (((index >> p) & 1u) != 0u) {
							put(base + static_cast<eng::u32>(p) * kObjPlane, kObjRow, x, y);
						}
					}
				}
			}
		}
	}

	bool add_actors() {
		m_actors.reset();
		const eng::u8* const sheet = m_sheet.view.data();
		for (eng::u8 i = 0; i < kBobCount; ++i) {
			const eng::u8 policy = static_cast<eng::u8>(i % kObjPolicies);
			const eng::u8 variant = static_cast<eng::u8>(i % kObjVariants);
			const eng::u8 index = static_cast<eng::u8>(variant + 1u); // registro COLOR
			const eng::u32 base = static_cast<eng::u32>(variant) * kObjStride;
			scene::ActorDesc d {};
			d.visual.pixels = eng::Span<const eng::u16> {
				reinterpret_cast<const eng::u16*>(sheet + base),
				static_cast<eng::usize>(kObjData / 2u)};
			d.visual.mask = eng::Span<const eng::u16> {
				reinterpret_cast<const eng::u16*>(sheet + base + kObjData),
				static_cast<eng::usize>(kObjMask / 2u)};
			d.visual.w = kObjW;
			d.visual.h = kObjH;
			d.visual.bitplanes = kObjPlanes;
			d.x = 0;
			d.y = 0;
			d.surface = 0u;
			d.z = static_cast<eng::u8>(10u + i);
			d.layout = graphics::BobLayout::Planar;
			if (policy == 0u) {
				d.transparency = scene::TransparencyMode::Mask1Bit;
				d.background = scene::BackgroundPolicy::ClearRect;
			} else if (policy == 1u) {
				d.transparency = scene::TransparencyMode::AdditiveOr;
				d.background = scene::BackgroundPolicy::ClearRect;
			} else {
				d.transparency = scene::TransparencyMode::Opaque;
				d.background = scene::BackgroundPolicy::SaveUnder;
				d.save[0] = m_save.mem_view_chip();
				d.save_words_per_row = 3u; // 32 px -> 2 palabras + guarda del shift
				d.save_height = kObjH;
			}
			// Necesidades de Copper del objeto: un arcoíris de `kObjCopperSteps` pasos a lo
			// largo de sus filas, en SU registro (`COLOR0<index>`), relativo a su Y. Así no
			// colisiona con otro objeto ni aunque compartan líneas de raster.
			for (eng::u8 s = 0; s < kObjCopperSteps; ++s) {
				eng::u16* colors = g_obj_pal[i][s];
				colors[index] = kObjRainbow[s];
				graphics::CopperIntent& need = g_obj_needs[i][s];
				need = graphics::CopperIntent {};
				need.kind = graphics::CopperIntentKind::PaletteLine;
				need.top = static_cast<eng::u16>(static_cast<eng::u16>(s) * d.visual.h /
								 kObjCopperSteps);
				need.bottom = need.top;
				need.colors = eng::PaletteWords {colors, static_cast<eng::u8>(index + 1u)};
				need.first = index; // COLOR0<index>
				need.count = 1u;
			}
			d.copper = eng::Span<const graphics::CopperIntent> {g_obj_needs[i], kObjCopperSteps};
			m_ids[i] = m_actors.add(d);
			if (!m_ids[i].valid()) {
				return false;
			}
#if K_086_PLANNER
			// Forma del objeto para la CAPA (setup): reusa el BOB del actor y su politica.
			m_sprites[i] = graphics::Sprite {m_actors.get(m_ids[i])->bob};
			graphics::DrawIntent di {};
			di.kind = graphics::DrawKind::Sprite;
			di.draw = m_actors.get(m_ids[i])->bob.draw;
			di.erase = (policy == 2u) ? graphics::BobErase::RestoreUnder
						  : graphics::BobErase::ClearRect;
			// Necesidades de copper del objeto (líneas RELATIVAS a su Y): el ejecutor las ancla en
			// `m_plan` al emitir (solo con `K_086_STATIC_COPPER=0`, que re-emite la lista cada frame).
			di.copper = eng::Span<const graphics::CopperIntent> {g_obj_needs[i], kObjCopperSteps};
			di.sheet = &m_sprites[i];
			if (!m_layer.add(di, 0, 0)) {
				return false;
			}
#endif
		}
		m_target = graphics::make_bob_target(m_bitmap.mem_view_chip(), kBytesPerRow, kHeight,
						    kPlanes, graphics::BobLayout::Planar,
						    kPlaneBytes);
		return true;
	}

	/// **Parte previa** del copper del frame (siempre): `begin_frame` + display + paleta + cielo.
	/// Las intenciones de **objeto** las añade quien corresponda (actores aquí en `finish`; el
	/// planner en el `emit` del frame, vía `SpritePlanExecutor::bind_copper`), ANTES de `finish`.
	void build_frame_pre() {
		ENG_PROF_BEGIN(kProfStatic);
		m_plan.begin_frame();
		m_plan.scheduler().emit_planes_display(0x2c81u, 0x2cc1u, 0x0038u, 0x00d0u, kBytesPerRow,
						       0x4200u, kPlanes, m_bitmap.mem_view_chip(), kPlaneBytes);
		m_plan.scheduler().emit_palette(kPalette.color);
		ENG_PROF_END(kProfStatic);
		// Cielo: `kSkyBands` intenciones repartidas por el raster (una por banda). Con
		// `K_086_SKY_BANDS=256` es un valor por línea (continuo). Las intenciones son
		// invariantes: van en `kSkyIntents` (constexpr) y se copian en un solo `add`.
		ENG_PROF_BEGIN(kProfSky);
		m_plan.add(kSkyIntents.v, kSkyBands);
		ENG_PROF_END(kProfSky);
	}

	/// **Parte final** del copper del frame: (con `K_086_STATIC_COPPER=0` y camino de actores) las
	/// necesidades de copper por objeto, luego `materialize` + `end_frame`.
	bool build_frame_finish() {
#if K_086_STATIC_COPPER == 0 && !K_086_PLANNER
		// Camino de actores: necesidades de cada objeto, con su (superficie, z).
		ENG_PROF_BEGIN(kProfObjCopper);
		for (eng::u8 i = 0; i < kBobCount; ++i) {
			const auto a = m_actors.get(m_ids[i]);
			if (!a.valid()) {
				continue;
			}
			const graphics::Frame f = scene::actor_current_frame(*a);
			const graphics::DirtyRect r = scene::actor_screen_rect(*a, f, 0, 0);
			scene::actor_add_copper(m_plan, *a, r.top, kFirstLine);
		}
		ENG_PROF_END(kProfObjCopper);
#endif
		ENG_PROF_BEGIN(kProfMaterialize);
		m_plan.materialize();
		ENG_PROF_END(kProfMaterialize);
		return m_plan.end_frame();
	}

	/// Compone el copper del frame completo (pre + finish). El **cielo** es constante: se construye
	/// siempre; con `K_086_STATIC_COPPER=1` se llama **una vez** (en `init`) y el frame no re-emite.
	bool build_frame() {
		build_frame_pre();
		return build_frame_finish();
	}

	eng::Block<eng::PlaneTag> m_bitmap {};
	eng::Block<eng::BobTag> m_sheet {};
	eng::Block<eng::BobTag> m_save {};
	eng::debug::HudFpsWindow m_fps_win {}; ///< ventana de fps10 (telemetria)
	eng::u32 m_bob_ok = 0u;                ///< self-check: BOB presentes en memoria
	eng::u32 m_bob_bad = 0u;               ///< self-check: BOB ausentes (deberia ser 0)
	graphics::FramePlan m_blits {};
	graphics::BobTarget m_target {};
	eng::copper::Plan m_plan {};
	scene::ActorStore<16> m_actors {};
	scene::ActorId m_ids[kBobCount > 0u ? kBobCount : 1u] {};
#if K_086_PLANNER
	graphics::Sprite m_sprites[kPlanCount] {};
	scene::DrawLayer<kPlanCount> m_layer {};
	eng::os::MsgPort<32u> m_port {};
	scene::SpritePlanExecutor m_exec {};
	graphics::DrawQueue<16u, scene::SpritePlanExecutor, eng::os::IntentDonePoster<32u>> m_queue {};
#endif
};

} // namespace

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);

	eng::amiga::AmigaBackend backend {};
	if (!backend.configure_memory({96u * 1024u, 8u * 1024u, 4u * 1024u})) {
		eng::debug::mark_failed(g_eng_run_status, 0x00008601u);
		return 0;
	}
	BobObjectsDemo game {};
	eng::App app {backend, game};
	// Polling (familia 212/DT-011): bajo un SO vivo la espera por señal puede perder el latido
	// y el engine la rechaza con 0xE212; el sondeo es la variante estable del runner.
	app.run_polling(0xffffu);

	return 0;
}
