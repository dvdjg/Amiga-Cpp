// Lanzar:
//   Depurar   : bash ./tools/build/build-demo.sh demos/techniques/amiga/os/081_background_tasks --debug   && bash ./tools/run/run-demo.sh demos/techniques/amiga/os/081_background_tasks --keep-running
//   Optimizada: bash ./tools/build/build-demo.sh demos/techniques/amiga/os/081_background_tasks --release && bash ./tools/run/run-demo.sh demos/techniques/amiga/os/081_background_tasks --keep-running

// Demo 081 - Tareas de fondo cooperativas (eng::task::BackgroundQueue).
//
// Demuestra el trabajo de fondo del engine: un proceso "pesado" rellena una barra
// progresiva mientras el bucle principal sigue animando la pantalla a 50 fps. La
// tarea NO bloquea el frame: el engine la drena en el hueco de VBlank (prioridad al
// bucle principal) y solo cuando el CPU estaria esperando.
//
//   - Display: 4 planos 320x256 (`scene::compose`, etapa display, sin cuadruplicado).
//   - Fondo (COLOR00): lo pulsa el bucle principal por CPU cada frame -> prueba viva
//     de que el juego sigue corriendo (la copperlist NO toca COLOR00).
//   - Barra (COLOR01, blanco): la rellena la tarea de fondo fila a fila. Su longitud
//     es el progreso (`progress().permille`), expuesto tambien en runStatus.detail.
//   - La tarea se adapta al barrido del CRT: si el raster ya va tarde (vpos > 220),
//     procesa la mitad por rebanada.
#include <eng/core/data/rtc.hpp>
#include <eng/api/api.hpp>
#include <eng/core/util/ring_buffer.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <exec/execbase.h>
#include <proto/exec.h>

#include "support/gcc8_c_support.h"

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

namespace {

namespace amiga = eng::amiga;
namespace scene = eng::graphics::composition;
namespace task = eng::task;

constexpr eng::u16 kWidth = 320;
constexpr eng::u16 kHeight = 256;
constexpr eng::u16 kBytesPerRow = kWidth / 8; // 40
constexpr eng::u8 kPlanes = 4;

/// La barra de progreso ocupa una banda central, para que el fondo pulsado (bucle
/// principal) siga siendo visible a su alrededor.
constexpr eng::u16 kBarTop = 96;
constexpr eng::u16 kBarRows = 64;

/// Banda donde el bucle principal dibuja por **hardware** una linea que barre (prueba
/// de que sigue vivo y, ademas, provoca esperas de Blitter donde el engine drena las
/// tareas de fondo via `set_blitter_service`).
constexpr eng::u16 kLineBandTop = 176;
constexpr eng::u16 kLineBandRows = 24;
constexpr eng::u32 kPlaneBytes = static_cast<eng::u32>(kBytesPerRow) * kHeight;

/// Recursos de la escena (constantes de compilación): validan la config contra el perfil y
/// acotan el presupuesto de Copper con `static_assert`, sin ejecutar la escena.
constexpr scene::SceneResources kSceneResources = scene::planar(kWidth, kHeight, kPlanes);
static_assert(scene::valid_scene(kSceneResources, scene::ocs_a500),
	      "081: config valida para el A500 (320x256, 4 planos)");
static_assert(scene::display_words(kSceneResources) == 36u,
	      "081: display emite 20 MOVEs fijos + 4 por plano");
static_assert(scene::palette_words(1u, 15u, 16u) == 30u, "081: palette = 15 colores x 2 palabras");
static_assert(scene::display_words(kSceneResources) + scene::palette_words(1u, 15u, 16u) <=
		      scene::copper_word_budget(kSceneResources),
	      "081: display + palette caben en la copperlist");

/// Paleta: COLOR00 lo controla el bucle principal (no la lista); COLOR01 = blanco
/// (la barra); COLOR02 = amarillo (la linea). El resto a negro.
constexpr eng::u16 kPalette[32] = {
	0x0000u, 0x0fffu, 0x0ff0u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
	0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
	0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
	0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
};

/// Ramps para pulsar el fondo (COLOR00) desde el bucle principal.
constexpr eng::u16 kRainbow[16] = {
	0x000u, 0x002u, 0x013u, 0x024u, 0x035u, 0x046u, 0x057u, 0x068u,
	0x069u, 0x06au, 0x06bu, 0x05cu, 0x04du, 0x03eu, 0x02fu, 0x01du,
};

/// Estado de la tarea de fondo: rellena la barra fila a fila.
struct FillTask {
	eng::u8* plane = nullptr;
	eng::u16 row = 0;
};

/// Rutina de fondo: rellena hasta `budget` filas (o la mitad si el raster va tarde)
/// y devuelve las filas hechas (1 fila = 1 unidad).
eng::u16 fill_bar_step(FillTask& t, const task::TaskSlice& slice) {
	const eng::u16 cap = (slice.vpos > 220u) ? static_cast<eng::u16>(slice.budget_units / 2u) : slice.budget_units;
	eng::u16 done = 0;
	while (done < cap && t.row < kBarRows) {
		eng::u8* p = t.plane + static_cast<eng::u32>(kBarTop + t.row) * kBytesPerRow;
		for (eng::u16 i = 0; i < kBytesPerRow; ++i) {
			p[i] = 0xffu;
		}
		++t.row;
		++done;
	}
	return done;
}

struct BackgroundDemo {
	/// Tarea del ciclo de vida: pulsa el fondo (COLOR00) por frame, ligada a la escena.
	struct FrameTask {
		BackgroundDemo* self = nullptr;
		void operator()() const { self->pulse_color(); }
	};
	void pulse_color() {
		m_hue = static_cast<eng::u8>((m_hue + 1u) & 0x0fu);
		m_backend->set_color(0, kRainbow[m_hue]);
	}

	void init(amiga::AmigaBackend& backend, eng::GameContext& context) {
		eng::debug::mark_init_started(g_eng_run_status);
		if (!backend.configure_memory({96u * 1024u, 4u * 1024u, 4u * 1024u})) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008101u);
			return;
		}

		if (!scene::compose(m_scene, backend.memory_manager(),
				    kSceneResources, scene::ocs_a500,
				    scene::display(scene::kPal320x256, scene::kBplcon0_4Planes),
				    scene::palette(eng::PaletteWords {kPalette, 16}, 1u, 15u))) {
			eng::debug::mark_failed(g_eng_run_status, 0x00008102u);
			return;
		}

		m_plane0 = m_scene.plane(0);
		m_plane1 = m_scene.plane(1);
		for (eng::u32 i = 0; i < static_cast<eng::u32>(kBytesPerRow) * kHeight; ++i) {
			m_plane0[i] = 0u;
		}
		m_scene.takeover(backend);

		// Tarea del ciclo de vida de la escena: pulsa el fondo cada frame (`tick()`).
		m_backend = &backend;
		m_frame_task.self = this;
		m_scene.on_frame(m_frame_task);

		// Proceso de fondo: la barra progresa fila a fila. El engine lo drena en el
		// hueco de VBlank; el bucle principal sigue teniendo prioridad.
		m_fill.plane = m_plane0.data();
		m_fill.row = 0;
		m_context = &context;
		if (context.background != nullptr) {
			m_task = context.background->add(task::task_token(m_fill, &fill_bar_step), kBarRows, /*slice*/ 1u);
			// En modo interrupt-driven el fondo corre en el bucle principal (la IRQ de
			// VBlank lo preempta); el cupo por frame acota cuanto fondo por frame.
			context.background->set_max_slices_per_frame(4u);
		}
		// Motor de fondo por IRQ del timer A de la CIA-A (nivel 2), continuo: avanza el
		// fondo a su propio ritmo, sin depender del frame. Si no se pudiera instalar, el
		// fondo no avanzaría (la demo no usa otro servicio de timer).
		(void)backend.background_timer_start(0x2000u, &BackgroundDemo::on_timer, *this);
		m_init_ok = true;
		eng::debug::mark_ready(g_eng_run_status, 0x0081u);
	}

	void update(amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!m_init_ok) return;

		// Bucle principal vivo: pulsa el fondo (COLOR00) por CPU cada frame, via la tarea
		// de ciclo de vida de la escena. El Copper no toca COLOR00, asi que el valor
		// persiste hasta el frame siguiente.
		m_scene.tick();

		// Elemento animado del bucle principal, dibujado por HW: limpia una banda y
		// traza una linea que baja. Ambos blits esperan al Blitter, y ahi el engine
		// drena las tareas de fondo (`set_blitter_service`) sin parar el juego.
		backend.blitter_clear(m_plane1.subspan(static_cast<eng::u32>(kLineBandTop) * kBytesPerRow),
				      1u, kBytesPerRow, kPlaneBytes, kWidth, kLineBandRows);
		const eng::s16 y = static_cast<eng::s16>(kLineBandTop + (m_line_y % kLineBandRows));
		backend.blitter_line(m_plane1, kBytesPerRow, 0, y, static_cast<eng::s16>(kWidth - 1), y);
		m_line_y = static_cast<eng::u16>((m_line_y + 2u) % kLineBandRows);

		if (context.background == nullptr) return;
		const task::TaskProgress p = context.background->progress(m_task);
		// Reloj de tiempo real: lee el TOD de la CIA-A (24 bits, 50 Hz PAL).
		m_clock = eng::time::from_tod(backend.cia_tod_ticks(), 50u);
		// Evidencia por canal lateral: progreso (permille) arriba y segundos del RTC abajo.
		// Media movil del rendimiento de fondo: `RingBuffer` guarda las ultimas
		// rebanadas (ventana de 16) y el promedio se publica arriba en `detail`. El
		// cociente es un desplazamiento (ventana potencia de dos), sin `__udivsi3`.
		eng::u32 sum = 0;
		for (eng::usize i = 0; i < m_slice_window.size(); ++i) {
			sum += m_slice_window[i];
		}
		const eng::u16 avg = static_cast<eng::u16>(sum >> 4u);
		g_eng_run_status.detail =
			(static_cast<eng::u32>(avg) << 16) | (m_clock.seconds & 0xffffu);

		if (p.finished()) {
			// Terminado: libera el slot (estaba en `Done`) y reinicia la barra para
			// mostrar el ciclo de nuevo.
			context.background->cancel(m_task);
			auto* band = m_plane0.data() + static_cast<eng::u32>(kBarTop) * kBytesPerRow;
			for (eng::u32 i = 0; i < static_cast<eng::u32>(kBytesPerRow) * kBarRows; ++i) {
				band[i] = 0u;
			}
			m_fill.row = 0;
			m_task = context.background->add(task::task_token(m_fill, &fill_bar_step), kBarRows, 1u);
		}
	}

	void render(amiga::AmigaBackend& backend, eng::GameContext& context) {
		eng::debug::probe_when_ready(g_eng_run_status, context.frame.frame_index);
	}

	/// Tarea del timer de CIA-A: drena una rebanada de la cola de fondo. Cuenta las
	/// IRQs para evidenciar que el timer recarga (se publica en `detail`).
	static void on_timer(BackgroundDemo& self, eng::u16 vpos) {
		++self.m_irq_count;
		if (self.m_context != nullptr && self.m_context->background != nullptr) {
			self.m_context->background->run_slice(self.m_context->frame.frame_index, vpos);
			// Guarda el rendimiento de esta rebanada para la media movil (ventana fija).
			self.m_slice_window.push_overwrite(
				self.m_context->background->last_slice_units());
		}
	}

private:
	scene::Scene m_scene {};
	amiga::AmigaBackend* m_backend = nullptr;
	FrameTask m_frame_task {};
	eng::PlaneBytes m_plane0 {};
	eng::PlaneBytes m_plane1 {};
	FillTask m_fill {};
	task::TaskHandle m_task {};
	eng::GameContext* m_context = nullptr;
	eng::u32 m_irq_count = 0;
	eng::time::TimeOfDay m_clock {};
	eng::util::RingBuffer<eng::u16, 16> m_slice_window {};
	eng::u8 m_hue = 0;
	eng::u16 m_line_y = 0;
	bool m_init_ok = false;
};

} // namespace

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);

	amiga::AmigaBackend backend {};
	BackgroundDemo game {};
	eng::Engine engine {backend, game};
	// Modo interrupt-driven: la IRQ de VBlank lleva el juego (update/render) y el bucle
	// principal es el trabajo de fondo (la barra progresiva), que la IRQ preempta.
	// Bajo el runner (AmigaDOS vivo) `Wait()` en el planificador puede quedarse dormido:
	// espera activa de VBlank (latido por IRQ + sondeo de VPOSR, familia 212/DT-011).
	backend.set_vblank_sleep(false);
	engine.run_frames(0xffff);

	return 0;
}
