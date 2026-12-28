#pragma once

/// \file game.hpp
/// **Fachada de juego**: `App` junta el bucle, la pantalla, la entrada y las tareas de fondo.
/// Reexporta, ya troceados por tema, el contexto de dibujo (`api/screen.hpp`: `Screen` +
/// `BlitStream`), la descripción del display (`api/display.hpp`: `GameDisplay`/`StartError`) y el
/// materializado del mundo retenido (`api/world_render.hpp`). El juego describe **qué quiere ver**
/// sin conocer el backend, `GameContext`, `FramePlan`, `Rasterizer` ni planos.
///
/// ```cpp
/// struct MyGame {
///     void init(auto& app);    // configura la escena (app.bind_scene(...))
///     void update(auto& app);  // logica del frame
///     void render(auto& app);  // dibujo: app.screen()...; app.present()
/// };
/// eng::amiga::AmigaBackend backend {};
/// MyGame game {};
/// eng::App app {backend, game};
/// app.run();
/// ```
///
/// El objetivo y el mapeo desde el API interno están en
/// `docs/engine/architecture/PUBLIC_GAME_API.md`; los principios, en `PUBLIC_API.md` §1.1.
/// Es **evolutivo**: cubre lo que ya existe y se amplía cuando lleguen los demás módulos.

#include <eng/api/device.hpp>
#include <eng/audio/audio_mode.hpp>
#include <eng/audio/sfx_bank.hpp>
#include <eng/audio/sfx_spec.hpp>
#include <eng/api/display.hpp>
#include <eng/ui/pointer.hpp>
#include <eng/api/screen.hpp>
#include <eng/api/game_api_types.hpp>
#include <eng/api/world_render.hpp>
#include <eng/core/types/box.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/util/expected.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/debug/telemetry.hpp>
#include <eng/engine.hpp>
#include <eng/field/bitmap_stage.hpp>
#include <eng/field/strip_layer.hpp>
#include <eng/field/scroll_ladder.hpp>
#include <eng/field/level_presenter.hpp>
#include <eng/field/draw_target.hpp>
#include <eng/graphics/blitter_state.hpp>
#include <eng/graphics/composition/compose.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/graphics/blit_job.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/bitmap_view.hpp>
#include <eng/setup/coherence.hpp>
#include <eng/hw/bus_budget.hpp>
#include <eng/graphics/palette32.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/input/input.hpp>
#include <eng/os/port.hpp>
#include <eng/os/os.hpp>
#include <eng/res/asset_cache.hpp>
#include <eng/res/budget.hpp>
#include <eng/scene/band_plan.hpp>
#include <eng/scene/bobs.hpp>
#include <eng/scene/display.hpp>
#include <eng/scene/plan.hpp>
#include <eng/scene/raster_plan.hpp>
#include <eng/scene/sprite_pass.hpp>
#include <eng/scene/world.hpp>
#include <eng/task/background.hpp>

/// Placement new mínimo del engine (sin heap): construcción en almacenamiento estático/al
/// lado del `App` (`own_world`/`bitmap_stage`). No asigna ni lanza.
#if defined(_MSC_VER)
// MSVC ya declara/define el placement new en <new> (vcruntime_new.h); definirlo
// aqui choca con C2084 cuando alguna cabecera o el consumidor incluye la STL.
#include <new>
#else
inline void* operator new(eng::usize, void* ptr) noexcept { return ptr; }
#endif

namespace eng {

namespace detail {
/// Almacenamiento estático por tipo para los mundos que posee el `App` (`App::own_world`).
/// No construye ni destruye por sí mismo: el `App` hace placement new/destroy; así un
/// mundo de ~99 KB no ocupa la pila del `App`. Vive en `.data` (no `.bss`) para conservar
/// la disposición de memoria del hunk cargado que usaba el `g_game` global: al pasar el
/// mundo a `.bss`, `reserve` de los bloques de tiles en Chip fallaba en Caverna.
/// \tparam T tipo del mundo almacenado (su tamaño define el array estático).
template <class T>
struct OwnedWorldStorage {
	alignas(16) inline static eng::u8 bytes[sizeof(T)] ENG_SECTION(".data") = {};
};
/// Tag de banco para objetos grandes propiedad del `App` (`App::own<T>()`).
struct OwnedCpuTag {};
/// Respaldo estático por tipo cuando la máquina no tiene Fast/Slow (A500 base): no exige
/// el add-on de 512 KB; vive en BSS y se paga en Chip solo si no hay RAM CPU disponible.
/// \tparam T tipo del objeto grande que se construye en el respaldo estático.
template <class T>
struct OwnedCpuFallback {
	alignas(16) inline static eng::u8 bytes[sizeof(T)] {};
};
} // namespace detail

/// **Informe de presupuesto del frame** visible al juego: Blitter (jobs/palabras y su estado) y
/// memoria Chip usada/libre. Es una foto del último `FramePlan` de `App`, no reserva ni ejecuta.
struct FrameBudgetReport {
	graphics::BlitBudget blit {};
	graphics::BlitBudgetReport blit_report {};
	eng::u32 chip_used = 0u;
	eng::u32 chip_free = 0u;
	bool memory_valid = false;
	eng::scene::SpriteLoadReport sprites {};
	eng::u8 audio_voices = 0u;
	eng::u8 audio_channels = 0u;
	eng::hw::BusBudgetResult bus {};

	/// **¿El último frame cabe en el presupuesto declarado?** `true` si el Blitter está `Ok`
	/// (sin avisos ni exceso), el bus A500 conserva slots (`remaining_slots >= 0`) y el reporte
	/// de sprites es `ok`. El juego lo consulta en `render`/`update` y lo pasa a
	/// `eng::budget_degrade`/`actor_animation_state` o decide degradar por su cuenta.
	[[nodiscard]] constexpr bool within_budget() const noexcept {
		return blit_report.status == graphics::BlitBudgetStatus::Ok &&
		       bus.remaining_slots >= 0 && sprites.ok;
	}

	/// **Motivo del exceso** en bits (para telemetría/gates): bit 0 = Blitter fuera de
	/// presupuesto (`status != Ok`), bit 1 = bus sin slots, bit 2 = reporte de sprites no `ok`.
	/// `0` equivale a `within_budget() == true`.
	[[nodiscard]] constexpr eng::u8 over_budget_flags() const noexcept {
		eng::u8 f = 0u;
		if (blit_report.status != graphics::BlitBudgetStatus::Ok) f |= 1u;
		if (bus.remaining_slots < 0) f |= 2u;
		if (!sprites.ok) f |= 4u;
		return f;
	}
};

/// **Aplicación de juego**: bucle + pantalla + tareas, sin exponer el backend ni `GameContext`.
/// El juego implementa `init(App&)`, `update(App&)` y `render(App&)` (con `auto&` para no nombrar
/// el tipo concreto).
template <class Backend, class Game>
class App : public eng::util::Noncopyable {
public:
	constexpr App(Backend& backend, Game& game) noexcept
		: m_backend(backend), m_game(game), m_engine(backend, m_adapter) {
		m_adapter.self = this;
		m_assets_view = make_game_assets(m_backend);
		m_save_view = make_save_store(m_backend);
	}
	constexpr App(Backend& backend, Game& game, MemoryManager& memory) noexcept
		: m_backend(backend), m_game(game), m_engine(backend, m_adapter), m_memory(memory) {
		m_adapter.self = this;
		m_assets_view = make_game_assets(m_backend);
		m_save_view = make_save_store(m_backend);
	}
	~App() {
		shutdown();
		destroy_owned_world();
		destroy_owned_cpu();
		for (u8 i = 0u; i < m_bitmap_owner_count; ++i) {
			if (m_memory.valid() && m_bitmap_owners[i].valid()) m_memory->chip().release(m_bitmap_owners[i]);
		}
	}
	/// Ejecuta el bucle del engine en el modo **IRQ mínima**: la IRQ de VBlank solo lleva el
	/// **latido** (el hook que alimenta el puerto de mensajes / el mini-SO) y `update`/`render`
	/// corren en el **bucle principal**. Registra el **hook de VBlank** que publica
	/// `MsgType::VBlank` en el puerto.
	void run(u32 frames = kRunIndefinitely) {
		m_engine.set_vblank_hook(&App::on_vblank, this);
		m_engine.run_frames(frames);
		if (frames != kRunIndefinitely) shutdown();
	}

	/// Igual que `run` pero con el bucle de **sondeo** del engine (`run_frames_polling`):
	/// `update -> wait_vblank -> render` en el bucle principal, con el hook de VBlank
	/// (mini-SO) llamado también desde ahí, **sin depender de la IRQ de VBlank**. Es la
	/// variante robusta bajo un SO vivo que reescribe `INTENA` y puede apagar `VERTB`
	/// (ver `docs/debugging/investigaciones/212-vblank-irq-apagada-por-el-so.md`); a cambio,
	/// la espera del VBlank es activa (la CPU sondea `VPOSR`) en vez de dormir en `Wait()`.
	void run_polling(u32 frames = kRunIndefinitely) {
		m_engine.set_vblank_hook(&App::on_vblank, this);
		m_engine.run_frames_polling(frames);
		if (frames != kRunIndefinitely) shutdown();
	}

	/// Detiene el backend antes de liberar la escena propia. Idempotente; `run()` también lo llama
	/// al acabar un número finito de frames, para hacer comprobable el ciclo de vida en integración.
	void shutdown() noexcept {
		if (!m_started || m_shutdown) return;
		if constexpr (requires(Backend& backend) { backend.stop_display(); }) {
			m_backend.stop_display();
		}
		m_shutdown = true;
	}

	/// Compone una escena propia desde el gestor de memoria preconfigurado por el composition root.
	/// El perfil de display es el de `GameDisplay::limits` (por defecto OCS/A500; `aga_a1200` es
	/// opt-in hasta validar la composición AGA en el runner). Una composición que no cabe no deja recursos parciales y
	/// puede corregirse antes de reintentar. NO VERIFICADA en hardware; HOST-234 prueba ownership y errores.
	[[nodiscard]] util::Expected<void, StartError> start() {
		if (m_started) return util::unexpected(StartError::AlreadyStarted);
		if (!m_memory.valid() || !m_memory->configured())
			return util::unexpected(StartError::MemoryUnavailable);
		const auto resources = scene_resources(m_display);
		if (!graphics::composition::validate(resources, m_display.limits).ok())
			return util::unexpected(StartError::InvalidDisplay);
		if (graphics::composition::chip_bytes_for(resources) > m_memory->chip().free_bytes())
			return util::unexpected(StartError::OutOfMemory);
		// Preflight del **bus DMA**: si la escena declarada (display + Blitter/Copper/CPU) agota el
		// bus del A500, falla rápido antes de componer (ver `eng/hw/bus_budget.hpp`/`BUS_BUDGET.md`).
		// El modelo es solo OCS/A500; en AGA se omite hasta que exista el modelo A1200 (ROADMAP J5).
		if (!m_display.limits.supports_aga &&
		    hw::amiga500_bus_budget(bus_budget_input(m_display)).remaining_slots < 0)
			return util::unexpected(StartError::BusOverBudget);
		// **Puntero de hardware** (`GameDisplay::hardware_cursor`): la estructura DMA vive en un
		// buffer **estático alineado** del propio ejecutable (el binario de las demos se carga en
		// Chip RAM), no en la arena de escena: reservarla ahí desplazaba las asignaciones de la
		// escena y cambiaba la alineación de los bitplanes (coste medido: la 306 pasaba de ~41 a
		// ~26 fps por la cuantización a 2 campos). El movimiento solo reescribe POS/CTL.
		m_pointer = {};
		if (m_display.hardware_cursor) {
			if (!m_pointer.bind(s_cursor_chip, ui::HardwareCursor::kBytes)) {
				return util::unexpected(StartError::OutOfMemory);
			}
			m_pointer.set_bounds(static_cast<s16>(m_display.width),
					     static_cast<s16>(m_display.height));
			m_pointer.move_to(static_cast<s16>(m_display.width / 2u),
					  static_cast<s16>(m_display.height / 2u));
		}
		const auto display_stage = graphics::composition::display(resources);
		const auto palette_stage = graphics::composition::palette(m_display.palette.words(),
									  kPaletteFirstColor, kPaletteEntries);
		// Etapa del **cursor** (siempre presente; no-op si el display no lo pidió): emite
		// `SPR0PT` + `SPREN` una vez; el seguimiento del ratón solo reescribe POS/CTL.
		const auto cursor_stage = [this](graphics::composition::Scene& sc) {
			m_pointer.emit_into(sc.scheduler());
		};
		// Efectos declarativos: los gradientes portables (`BackgroundGradient`) y las
		// intenciones internas de demos de bajo nivel se añaden al mismo plan y se materializan
		// una sola vez, para que el orden por scanline sea global.
		const auto effects_stage = [this](graphics::composition::Scene& sc) {
			if (!m_display.intents.empty()) {
				sc.plan().add(m_display.intents.data(),
					      static_cast<u16>(m_display.intents.size()));
			}
			if (!m_display.gradients.empty()) {
				graphics::composition::add_background_gradients(
					sc.plan(), m_display.gradients, m_display.height,
					&m_display.palette.color[0]);
			}
			sc.plan().materialize();
			m_grad_binding = {};
			(void)graphics::composition::bind_background_gradients(
				sc.plan(), m_display.gradients, m_display.height, m_grad_binding);
		};
		const bool composed = graphics::composition::compose(
			m_owned_scene, *m_memory.get(), resources, m_display.limits,
			display_stage, palette_stage, cursor_stage, effects_stage);
		if (!composed) {
			m_owned_scene.release();
			return util::unexpected(StartError::CompositionFailed);
		}
		m_scene = m_owned_scene;
		m_started = true;
		if constexpr (requires(Backend& backend, graphics::composition::Scene& scene) { scene.takeover(backend); }) {
			m_owned_scene.takeover(m_backend);
		}
		if constexpr (requires(Backend& backend, graphics::composition::Scene& scene) { backend.install_raster(scene); }) {
			m_backend.install_raster(m_owned_scene);
		}
		return {};
	}

	/// Declara recursos del display antes de `start()`; no altera una escena ya compuesta.
	[[nodiscard]] bool set_display(const GameDisplay& display) noexcept {
		if (m_started || m_display_bound_from_scene) return false;
		m_display = display;
		return true;
	}
	[[nodiscard]] const GameDisplay& display() const noexcept { return m_display; }
	/// **Puntero de hardware** del display (`GameDisplay::hardware_cursor`); `nullptr` si no se
	/// pidió. La app lo mueve con los deltas del ratón (`move_by`) o lo oculta (`set_hidden`).
	[[nodiscard]] ui::Pointer* cursor() noexcept { return m_pointer.valid() ? &m_pointer : nullptr; }
	[[nodiscard]] const ui::Pointer* cursor() const noexcept {
		return m_pointer.valid() ? &m_pointer : nullptr;
	}
	[[nodiscard]] u32 remaining_chip() const noexcept {
		return m_memory.valid() ? m_memory->chip().free_bytes() : 0u;
	}

	/// **Pila de escenas** (title→game→gameover) para juegos con estados. Una escena es un objeto
	/// con `enter/exit/update/render(App&)` (los que falten se detectan con `requires`). Mientras
	/// haya una escena en la pila, su `update`/`render` **sustituyen** a los del `Game`; el `Game`
	/// sigue siendo el *composition root* que empuja la primera escena. El llamador conserva la
	/// vida de la escena (igual que con el `Game&`). Sin heap ni vtable: capacidad fija
	/// `kMaxScenes` y despacho por thunks de puntero a función.
	template <class Scene>
	[[nodiscard]] bool push_scene(Scene& scene) {
		if (m_scene_depth >= kMaxScenes) return false;
		SceneSlot& slot = m_scenes[m_scene_depth];
		slot = SceneSlot {
			&scene,
			[](void* o, App& a) {
				if constexpr (requires(Scene& s, App& app) { s.enter(app); })
					static_cast<Scene*>(o)->enter(a);
			},
			[](void* o, App& a) {
				if constexpr (requires(Scene& s, App& app) { s.exit(app); })
					static_cast<Scene*>(o)->exit(a);
			},
			[](void* o, App& a) {
				if constexpr (requires(Scene& s, App& app) { s.update(app); })
					static_cast<Scene*>(o)->update(a);
			},
			[](void* o, App& a) {
				if constexpr (requires(Scene& s, App& app) { s.render(app); })
					static_cast<Scene*>(o)->render(a);
			},
		};
		++m_scene_depth;
		slot.enter(slot.obj, *this);
		return true;
	}

	/// Saca la escena superior (llama a su `exit`). `false` si la pila ya está vacía.
	bool pop_scene() {
		if (m_scene_depth == 0u) return false;
		--m_scene_depth;
		SceneSlot& slot = m_scenes[m_scene_depth];
		slot.exit(slot.obj, *this);
		return true;
	}

	/// Vacía la pila (con `exit` de cada escena) y empuja `scene`. `false` si no cabe.
	template <class Scene>
	[[nodiscard]] bool set_scene(Scene& scene) {
		while (pop_scene()) {}
		return push_scene(scene);
	}

	[[nodiscard]] u16 scene_depth() const noexcept { return m_scene_depth; }

	[[nodiscard]] u32 frame() const noexcept { return m_frame; }
	/// Pide terminar el bucle del `App` al acabar el frame actual: `run_demo`/`run_game`
	/// retornan, se restaura el sistema y `flush_saves()` persiste los slots de `app.save()`.
	void request_stop() noexcept { m_engine.request_stop(); }
	/// `true` si `request_stop()` ya se pidió; el bucle no inicia más frames.
	[[nodiscard]] bool stop_requested() const noexcept { return m_engine.stop_requested(); }
	[[nodiscard]] task::BackgroundQueue& tasks() noexcept { return *m_context.get()->background; }

	/// **Ganchos de frame** opcionales (nivel S/P; los instala el arranque D `run_game` para
	/// sondeo de entrada y overlays de host sin que el juego los nombre). `before_update` corre
	/// al inicio de cada `update` (antes de la lógica de la escena/juego), `after_update` al
	/// final del `update` (tras las pasadas de sprites/scroll) y `after_render` tras el render.
	struct FrameHooks {
		void* ctx = nullptr;                    ///< contexto opaco del llamador (no lo posee el App).
		void (*before_update)(void*) = nullptr; ///< se llama antes de la lógica del frame.
		void (*after_update)(void*) = nullptr;  ///< se llama tras la lógica y pasadas del frame.
		void (*after_render)(void*) = nullptr;  ///< se llama tras el render del frame.
	};
	/// Instala los ganchos de frame (por defecto ninguno). El contexto lo posee el llamador y
	/// debe sobrevivir al `App`.
	/// \param hooks tabla de ganchos y contexto opaco.
	void set_frame_hooks(const FrameHooks& hooks) noexcept { m_frame_hooks = hooks; }
	/// \return ganchos de frame vigentes.
	[[nodiscard]] const FrameHooks& frame_hooks() const noexcept { return m_frame_hooks; }

	/// **Estado de entrada del frame** (joystick/pads, ratón, teclado). El juego lo lee
	/// (`app.input().pad0.fire`, `app.input().mouse.dx`, `app.input().key(0x45)`) o lo
	/// rellena con el sondeo de plataforma (`eng::platform::poll_input(app.input())`) hasta
	/// que el mini-SO de mensajes lo sustituya. Devuelve el tipo D `eng::Input` (deriva del
	/// agregado del engine para conservar la compatibilidad de los backends de entrada).
	[[nodiscard]] Input& input() noexcept { return m_input; }

	/// **Puerto de mensajes del sistema** (mini-SO `eng::os`): el hook de VBlank y la IRQ BLIT
	/// publican aquí; el juego lo consume en `update` con `while (app.port().try_get(m)) { ... }`.
	[[nodiscard]] eng::os::MsgPort<16>& port() noexcept { return m_port; }

	/// **Drena** el puerto de mensajes (sin bloquear) y descarta lo que no se vaya a procesar;
	/// el juego lo llama si no consume `port()` directamente. Los contadores del sistema
	/// (`vblank_count`/`blitdone_count`) los actualizan los **productores** (hook de VBlank y
	/// callback de blit), de modo que son correctos aunque el juego consuma o drene el puerto.
	void pump() noexcept {
		eng::os::Msg m;
		while (m_port.pop(m)) {
			(void)route_resource_io(m);
		}
	}
	[[nodiscard]] u32 vblank_count() const noexcept { return m_vblank_count; }
	[[nodiscard]] u32 blitdone_count() const noexcept { return m_blitdone_count; }

	/// **Política de sincronización de frame** (`TIME-010` de
	/// `vblank-timer-inconsistencies.md`). Elige cómo se notifica el VBlank, **sin duplicar** el
	/// contador de secuencia (una sola fuente de verdad: `m_vblank_count`).
	///
	/// - `Event`: mantiene la compatibilidad histórica: publica un `MsgType::VBlank` **FIFO** por
	///   IRQ en `port()` (puede desbordar una cola de 16 si el juego no la drena). Útil cuando el
	///   juego quiere **un mensaje por interrupción**.
	/// - `Latch` (**recomendado**): no encola nada; la app lee la **instantánea coherente**
	///   `{sequence, missed}` con `take_frame_tick()`. El `VBlankLatch` del mini-SO (`eng::os`) ya
	///   lleva la cuenta de pisados, así que no se pierde información.
	/// - `Disabled`: ni mensaje ni latch de la app; el contador sigue avanzando (el backend mide
	///   igual el VBlank). Para juegos que gestionan su propio sincronismo.
	///
	/// `ActiveWait`/`External` (espera activa / reloj externo) se expresan con `Disabled` + el
	/// `wait_vblank()` del backend cuando aplique; el contador del backend sigue siendo el mismo.
	enum class FrameSyncMode : eng::u8 { Event, Latch, Disabled };

	/// Fija la **política de notificación de VBlank**. Por defecto `Event` (comportamiento
	/// histórico). Debe llamarse antes de `run()`/`present()` (normalmente al inicio de `init`).
	void set_frame_sync(FrameSyncMode mode) noexcept { m_frame_sync = mode; }
	[[nodiscard]] FrameSyncMode frame_sync() const noexcept { return m_frame_sync; }

	/// **Instantánea latched del último VBlank** (modo `Latch`): secuencia del último latido y
	/// cuántos VBlanks se pisaron sin consumir desde la llamada anterior. Mismo contrato que
	/// `os::take_vblank`: como máximo hay un tick pendiente y `missed` cuenta los perdidos.
	/// `false` si no hay un VBlank nuevo desde la última lectura (o en modo `Event`/`Disabled`, en
	/// los que usa `os::take_vblank`/`vblank_count`).
	[[nodiscard]] bool take_frame_tick(eng::os::VBlankTick& out) noexcept {
		return eng::os::take_vblank(m_frame_latch, out);
	}

	/// **Blit asíncrono con notificación al puerto**: arranca la copia por Blitter y, cuando
	/// termina la IRQ BLIT, publica un `MsgType::BlitDone` (y sube `blitdone_count`). `false`
	/// si el backend no lo soporta o no cabe. La lógica puede encadenar trabajo en `update`.
	bool blitter_memcpy_async(eng::Span<u8> dst, eng::Span<const u8> src) {
		if constexpr (requires(Backend& b, eng::Span<u8> d, eng::Span<const u8> s, App& a) {
				      b.blitter_memcpy_async(d, s, &App::on_blit_done, a);
			      }) {
			return m_backend.blitter_memcpy_async(dst, src, &App::on_blit_done, *this);
		} else {
			(void)dst;
			(void)src;
			return false;
		}
	}

	/// **Audio del backend** (SFX + música) si lo expone: `app.audio().play_sfx(...)`. Es un
	/// template para no exigir `audio()` a backends que no lo tengan (se instancia al usarlo).
	template <class B = Backend>
	[[nodiscard]] decltype(auto) audio() {
		return m_backend.audio();
	}

	/// **Arranca el audio del backend** (`AudioSystem` + mixer) una vez, después del takeover
	/// del display (el mixer instala su IRQ de audio) y antes de `play_music`/`play_sfx`. El
	/// juego no llama a `AudioSystem::init` ni reserva el buffer del mixer a mano. Devuelve
	/// `false` si el backend no tiene audio o la reserva falla.
	template <class B = Backend>
	bool audio_init() {
		if constexpr (requires(B& b) { b.audio_init(); }) {
			return m_backend.audio_init();
		} else if constexpr (requires(B& b) { b.audio().init(b.memory_manager()); }) {
			return m_backend.audio().init(m_backend.memory_manager());
		} else {
			return false;
		}
	}

	/// Como `audio_init()`, con perfil explícito (`AudioMode::MusicOnly` evita el mixer SW y su IRQ).
	template <class B = Backend>
	bool audio_init(const eng::audio::AudioConfig& cfg) {
		if constexpr (requires(B& b) { b.audio_init(cfg); }) {
			return m_backend.audio_init(cfg);
		} else if constexpr (requires(B& b) { b.audio().init(b.memory_manager(), cfg); }) {
			return m_backend.audio().init(m_backend.memory_manager(), cfg);
		} else {
			(void)cfg;
			return false;
		}
	}

	/// **Música por nombre de asset**: une `assets().music(name)` + `audio().play_music(...)`, de
	/// modo que el juego no nombra `MusicModule` ni elige formato; el engine detecta formato y
	/// buffer de descompresión (§2). Es la llamada de la música **de una escena**: en el `enter` de
	/// la escena. La siguiente `play_music` con otro módulo detiene la anterior, repetir el mismo
	/// módulo no la reinicia, y `stop_music()` la para (una escena sin música la silencia en su
	/// `enter`). Templates para no exigir `assets()`/`audio()`.
	template <class B = Backend>
	bool play_music(eng::util::StringView name) {
		if constexpr (requires(B& b, eng::util::StringView n) {
				      b.audio().play_music(b.game_assets().music(n));
			      }) {
			return m_backend.audio().play_music(m_backend.game_assets().music(name));
		} else if constexpr (requires(B& b, eng::util::StringView n) {
				      b.audio().play_music(b.assets().music(n));
			      }) {
			return m_backend.audio().play_music(m_backend.assets().music(name));
		} else {
			return false;
		}
	}

	/// Detiene la música actual (ver `play_music`). No falla si el backend no tiene audio.
	template <class B = Backend>
	void stop_music() {
		if constexpr (requires(B& b) { b.audio().stop_music(); }) {
			m_backend.audio().stop_music();
		}
	}

	/// `true` si hay música sonando según el backend (el contrato de host simula el estado).
	/// Útil para HUD/ajustes o para no relanzar un tema que ya suena.
	template <class B = Backend>
	[[nodiscard]] bool music_playing() {
		if constexpr (requires(B& b) { b.audio().music_playing(); }) {
			return m_backend.audio().music_playing();
		} else if constexpr (requires(B& b) { b.game_audio().music_playing(); }) {
			return m_backend.game_audio().music_playing();
		} else if constexpr (requires(B& b) { b.game_audio().system().music_playing(); }) {
			return m_backend.game_audio().system().music_playing();
		} else {
			return false;
		}
	}

	/// Volumen maestro de juego (0..64; se satura a 64). Reparte entre música y SFX según el
	/// backend; el juego no nombra `AudioSystem` ni el mezclador.
	template <class B = Backend>
	void set_master_volume(u8 volume) {
		const u8 v = volume > 64u ? 64u : volume;
		if constexpr (requires(B& b) { b.game_audio().set_master_volume(u8 {}); }) {
			m_backend.game_audio().set_master_volume(v);
		} else if constexpr (requires(B& b) { b.audio().set_master_volume(u8 {}); }) {
			m_backend.audio().set_master_volume(v);
		}
	}

	/// Volumen de la música (0..64; se satura a 64), sin tocar los SFX.
	template <class B = Backend>
	void set_music_volume(u8 volume) {
		const u8 v = volume > 64u ? 64u : volume;
		if constexpr (requires(B& b) { b.game_audio().set_music_volume(u8 {}); }) {
			m_backend.game_audio().set_music_volume(v);
		} else if constexpr (requires(B& b) { b.audio().set_music_volume(u8 {}); }) {
			m_backend.audio().set_music_volume(v);
		}
	}

	/// Volumen de los SFX (0..64; se satura a 64), sin tocar la música.
	template <class B = Backend>
	void set_sfx_volume(u8 volume) {
		const u8 v = volume > 64u ? 64u : volume;
		if constexpr (requires(B& b) { b.game_audio().set_sfx_volume(u8 {}); }) {
			m_backend.game_audio().set_sfx_volume(v);
		} else if constexpr (requires(B& b) { b.audio().set_sfx_volume(u8 {}); }) {
			m_backend.audio().set_sfx_volume(v);
		}
	}

	/// **Almacén de guardado D** (`eng::SaveStore`): récords, ajustes y progreso en slots con
	/// nombre lógico (`[A-Za-z0-9_-]`, hasta 20 caracteres) y payload de hasta 512 bytes.
	/// `read`/`write`/`erase` encapsulan cabecera `ESV1` + longitud + checksum y delegan en el
	/// backend; el juego no ve ficheros ni DOS. En Amiga la escritura se difiere al cierre de la
	/// sesión (sin AmigaDOS con el sistema tomado) y en host se simula en memoria.
	/// \return referencia al almacén ligado al backend (válido aunque el backend no persista).
	[[nodiscard]] SaveStore& save() noexcept { return m_save_view; }
	/// Variante constante para consultas desde `render`/`update` sin modificar el almacén.
	[[nodiscard]] const SaveStore& save() const noexcept { return m_save_view; }

	/// **Audio de juego** (`GameAudio` del backend si lo expone): banco por nombre, política de
	/// voces (cooldown/límite) y ducking. El juego normal usa `define_sfx` + `play_sfx`; esta
	/// vista es el escape para volúmenes (`set_music_volume`/`set_duck_volume`) o el banco.
	template <class B = Backend>
	[[nodiscard]] decltype(auto) game_audio() {
		return m_backend.game_audio();
	}

	/// **Declara la política de un SFX por nombre de asset** (`SfxOptions`: prioridad, instancias
	/// simultáneas máximas, cooldown en frames y ducking de la música). Resuelve la muestra del
	/// manifiesto por nombre en el `GameAssets` del backend y la registra en el `SampleBank` de
	/// su `GameAudio`; después `play_sfx(name)` aplica esa política. Llamar en `init` **antes**
	/// de `play_sfx`; el nombre debe ser estático (literal/tabla: el banco guarda un `StringView`).
	/// Devuelve `false` si el backend no tiene audio de juego, el asset no existe o la muestra
	/// está vacía. Requiere `audio_init()` antes de disparar (no para registrar).
	template <class B = Backend>
	bool define_sfx(eng::util::StringView name, SfxOptions options = {}) {
		eng::audio::SfxSpec spec {};
		spec.priority = options.priority;
		spec.max_instances = options.max_instances;
		spec.cooldown_frames = options.cooldown_frames;
		spec.duck_music = options.duck_music;
		if constexpr (requires(B& b, eng::util::StringView n) {
				      b.define_sfx_asset(n, eng::audio::SfxSpec {});
			      }) {
			return m_backend.define_sfx_asset(name, spec);
		} else {
			(void)name;
			(void)spec;
			return false;
		}
	}

	/// **SFX por nombre de asset**: si el nombre se declaró con `define_sfx`, dispara por el
	/// `GameAudio` del backend (aplica cooldown, máximo de instancias, prioridad y ducking del
	/// `SfxOptions`; el parámetro `priority` no se usa entonces). Si no está declarado, cae al
	/// camino directo: resuelve la muestra del manifiesto y la reproduce con `priority`.
	/// Devuelve el canal asignado o `-1` si no hay audio/sample/voz o la política lo rechaza.
	/// El juego no nombra `SfxSample`, `SfxDef` ni canales.
	template <class B = Backend>
	eng::s32 play_sfx(eng::util::StringView name, eng::s16 priority = 0) {
		if constexpr (requires(B& b, eng::util::StringView n) {
				      b.game_audio().has(n);
				      b.game_audio().play(n, eng::u32 {});
			      }) {
			if constexpr (requires(B& b, eng::util::StringView n) {
					      b.game_audio().bank().find_id(n);
				      }) {
				// Una sola búsqueda por nombre (el banco resuelve id y `play(id)` lo usa).
				auto& ga = m_backend.game_audio();
				const auto id = ga.bank().find_id(name);
				if (id != eng::audio::kSfxInvalid) {
					return static_cast<eng::s32>(ga.play(id, m_frame));
				}
			} else if (m_backend.game_audio().has(name)) {
				return static_cast<eng::s32>(m_backend.game_audio().play(name, m_frame));
			}
		}
		if constexpr (requires(B& b, eng::util::StringView n) {
				      b.audio().play_sfx(b.game_assets().sample(n), eng::s16 {});
			      }) {
			return m_backend.audio().play_sfx(m_backend.game_assets().sample(name), priority);
		} else if constexpr (requires(B& b, eng::util::StringView n) {
				      b.audio().play_sfx(b.assets().sample(n), eng::s16 {});
			      }) {
			return m_backend.audio().play_sfx(m_backend.assets().sample(name), priority);
		} else {
			return -1;
		}
	}

	/// **Assets de dominio del backend** (`sprite`/`music`/`sample`/`tilemap` por nombre):
	/// manifiesto registrado, separado del runtime E/S de `assets()`. Si el backend aún no los
	/// expone, esta llamada no compila (template): el juego usa el camino de su backend.
	template <class B = Backend>
	[[nodiscard]] decltype(auto) game_assets() {
		return m_backend.game_assets();
	}

	/// **Tilemap de juego por nombre** (`game_assets().tilemap`): listo para `set_tilemap`.
	template <class B = Backend>
	[[nodiscard]] auto tilemap(eng::util::StringView name) {
		return m_backend.game_assets().tilemap(name);
	}

	/// **Carga tipada por nombre** (`app.load<TilemapView>("level")`,
	/// `app.load<Sprite>("hero")`, `app.load<AudioSample>("boom")`): resuelve el asset de
	/// dominio ya registrado por el manifiesto; no elige banco ni decodifica bytes.
	/// \tparam T tipo de dominio (`Sprite`, `AudioSample`, `MusicModule`, `TilemapView` o tag).
	/// \param name nombre lógico del asset.
	template <class T, class B = Backend>
	[[nodiscard]] T load(eng::util::StringView name) {
		return m_backend.game_assets().template load<T>(name);
	}

	/// **Overlay de depuración del backend** (texto/rectángulos sobre el frame), si lo expone.
	/// Es la vía de las demos para rotular estado sin romper la abstracción. Template para no
	/// exigir `debug()` a backends que no lo tengan.
	template <class B = Backend>
	[[nodiscard]] decltype(auto) debug() {
		return m_backend.debug();
	}

	/// **Presupuesto de memoria** (`app.resources().used_chip()`/`can_fit_chip(...)`): vista
	/// de solo lectura de las arenas para decidir si un recurso cabe antes de pedirlo. La
	/// caché de assets + `load<T>` se construye encima (ver `PUBLIC_GAME_API.md` §2.1.4).
	template <class B = Backend>
	[[nodiscard]] res::Budget resources() noexcept {
		return res::Budget {m_backend.memory_manager()};
	}

	/// **Telemetría de memoria** para el panel de depuración: rellena `Telemetry` desde los
	/// bancos del backend (reservas reales) + la scratch de frame. El juego aporta `fps_x100`/
	/// `frames`; lo demás sale de aquí. Ver `debug::draw_telemetry`.
	[[nodiscard]] eng::debug::Telemetry telemetry() noexcept {
		eng::debug::Telemetry t {};
		eng::debug::telemetry_from(m_backend.memory_manager(), m_backend.memory(), t);
		return t;
	}

	/// **Presupuesto del frame** para el juego: copia del `BlitBudget`/`BlitBudgetReport` del
	/// `FramePlan` actual más Chip usado/libre. No vacía el plan; sirve para decidir degradación.
	[[nodiscard]] FrameBudgetReport frame_budget() const noexcept {
		FrameBudgetReport report {};
		report.blit = m_plan.blit_budget();
		report.blit_report = m_plan.blit_budget_report();
		for (u8 i = 0u; i < m_sprite_pass_count; ++i) {
			if (m_sprite_passes[i].valid()) report.sprites.merge(m_sprite_passes[i]->last_report());
		}
		if constexpr (requires(Backend& b) { b.audio().active_sfx_voices(); b.audio().total_sfx_channels(); }) {
			report.audio_voices = m_backend.audio().active_sfx_voices();
			const u32 channels = m_backend.audio().total_sfx_channels();
			report.audio_channels = channels > 255u ? 255u : static_cast<u8>(channels);
		}
		if (m_memory.valid()) {
			report.chip_used = m_memory.get()->chip().used_bytes();
			report.chip_free = m_memory.get()->chip().free_bytes();
			report.memory_valid = true;
		}
		eng::hw::BusBudgetInput bus = bus_budget_input(m_display);
		bus.blitter_words = report.blit.words;
		bus.audio_channels = report.audio_voices;
		report.bus = eng::hw::amiga500_bus_budget(bus);
		return report;
	}

	/// **Configura la memoria del backend** (budget por banco). Normalmente en `init`; el motor
	/// podría fijarlo solo a partir del perfil de hardware (pendiente).
	/// \param cfg  presupuesto por banco, en **bytes** (`chip_bytes`/`slow_bytes`/`frame_bytes`/
	///             `fast_bytes`); un campo a 0 = no reservar ese banco.
	/// \return `true` si los bancos pedidos se reservaron; `false` si alguno no cupo.
	template <class B = Backend>
	bool configure_memory(const MemoryConfig& cfg) {
		return m_backend.configure_memory(cfg);
	}

	/// **Bancos / arenas** (solo si el juego reserva a mano; lo normal es que no lo necesite:
	/// assets/actores/música reservan por dentro). Devuelve lo que exponga el backend.
	template <class B = Backend>
	[[nodiscard]] decltype(auto) memory_manager() {
		return m_backend.memory_manager();
	}

	/// **Assets tipados por nombre de nivel D** (`app.assets().sprite("hero")`,
	/// `app.assets().tileset("level")`, `music`, `sample`, `palette`, `bitmap`): resuelve el
	/// nombre del manifiesto contra el registro del backend sin exponer bloques, leases ni
	/// reservas. El adaptador lo construye el `App` una vez y lo enlaza al backend.
	[[nodiscard]] GameAssets& assets() noexcept { return m_assets_view; }
	[[nodiscard]] const GameAssets& assets() const noexcept { return m_assets_view; }

	/// **Carga un asset** por id (declara + lanza la E/S asíncrona): atajo de
	/// `app.assets().load(path, size, policy)`. `0` si no cabe; la carga se completa al drenar
	/// el puerto (`pump()`/`route_resource_io`) con los `FileDone`. En backends sin runtime de
	/// assets devuelve `0`. La decodificación tipada (`load<T>`) llegará con los decoders.
	/// \param path     ruta del recurso (se normaliza por el VFS).
	/// \param size     tamaño esperado en bytes (para reservar antes de leer).
	/// \param request  banco pedido (`Chip`/`Fast`/…; ver `res::MemoryRequest`).
	/// \param prio     prioridad en la caché (mayor = se desaloja antes).
	/// \return id de asset (`res::AssetId`), o `0` si no cabe en el banco pedido.
	template <class B = Backend>
	eng::u16 load_asset(const char* path, eng::u32 size,
			    res::MemoryRequest request = res::MemoryRequest::Chip, eng::u8 prio = 128u) {
		if constexpr (requires(B& b, const char* p, eng::u32 s, res::MemoryRequest req, eng::u8 pr) {
				      b.assets().load(p, s, req, pr);
			      }) {
			return m_backend.assets().load(path, size, request, prio);
		} else {
			(void)path;
			(void)size;
			(void)request;
			(void)prio;
			return 0u;
		}
	}

	/// **Enruta** un mensaje de E/S a los recursos del backend (caché de assets). `true` si lo
	/// consumió. `pump()` ya lo hace; llámalo tú si consumes `port()` a mano.
	template <class B = Backend>
	bool route_resource_io(const eng::os::Msg& m) {
		if constexpr (requires(B& b, const eng::os::Msg& mm) { b.assets().on_msg(mm); }) {
			return m_backend.assets().on_msg(m);
		} else {
			(void)m;
			return false;
		}
	}

	/// `true` si el asset `id` ya está cargado (`Ready`).
	template <class B = Backend>
	[[nodiscard]] bool asset_ready(eng::u16 id) const {
		if constexpr (requires(const B& b, eng::u16 i) { b.assets().state(i); }) {
			return m_backend.assets().state(id) == res::AssetState::Ready;
		} else {
			(void)id;
			return false;
		}
	}

	/// Vista no propietaria para consultar el banco/generación del asset antes de usarlo.
	template <class B = Backend>
	[[nodiscard]] res::AssetView asset_view(eng::u16 id) const {
		if constexpr (requires(const B& b, eng::u16 i) { b.assets().view(i); }) {
			return m_backend.assets().view(id);
		} else {
			(void)id;
			return {};
		}
	}

	/// Retiene un asset hasta que el objeto move-only se destruya o se reinicie explícitamente.
	template <class B = Backend>
	[[nodiscard]] res::AssetLease asset_lease(eng::u16 id) {
		if constexpr (requires(B& b, eng::u16 i) { b.assets().lease(i); }) {
			return m_backend.assets().lease(id);
		} else {
			(void)id;
			return {};
		}
	}

	/// Retención para recursos Chip mientras un consumidor de DMA (música/Blitter) siga activo.
	template <class B = Backend>
	[[nodiscard]] res::AssetDmaLease asset_dma_lease(eng::u16 id) {
		if constexpr (requires(B& b, eng::u16 i) { b.assets().lease_dma(i); }) {
			return m_backend.assets().lease_dma(id);
		} else {
			(void)id;
			return {};
		}
	}

	/// **Vista tipada** del asset `id` (`Tag` de dominio): vacía si aún no está `Ready`. La
	/// "decodificación" es la reinterpretación al dominio (los bytes se cargan tal cual).
	template <class Tag, class B = Backend>
	[[nodiscard]] eng::ByteView<Tag> asset(eng::u16 id) {
		if constexpr (requires(B& b, eng::u16 i) { b.assets().template bytes<Tag>(i); }) {
			return m_backend.assets().template bytes<Tag>(id);
		} else {
			(void)id;
			return {};
		}
	}

	/// **Carga tipada** de un asset desde fichero: declara + lanza (asíncrona) y devuelve su
	/// id. Cuando `asset_ready(id)`, `asset<Tag>(id)` da la vista de dominio. `0` si no cabe o
	/// el backend no tiene runtime de assets. (`PUBLIC_GAME_API.md` §2.1.4.)
	template <class Tag, class B = Backend>
	eng::u16 load(const char* path, eng::u32 size, res::MemoryRequest request = res::MemoryRequest::Chip,
		      eng::u8 prio = 128u) {
		return load_asset<B>(path, size, request, prio);
	}

	/// El juego registra su escena (en `init`); `screen()`/`present()` la usan.
	void bind_scene(graphics::composition::Scene& scene) noexcept {
		if (!m_started) {
			m_scene = scene;
			m_display.width = scene.width();
			m_display.height = scene.height();
			m_display.color_depth = scene.planes();
			m_display.layout = scene.layout() == graphics::composition::SceneLayout::Interleaved
					   ? graphics::PlaneLayout::Interleaved : graphics::PlaneLayout::Contiguous;
			m_display_bound_from_scene = true;
		}
	}

	/// Añade una región opaca de fondo en coordenadas de mundo. `depth` ordena la composición;
	/// los fondos con profundidad mayor se aplican encima de los de menor profundidad.
	[[nodiscard]] Ref<scene::Layer> add_background(const char* id, u8 depth, Box bounds, u8 color) noexcept {
		if (id == nullptr || bounds.empty() || bounds.x < 0 || bounds.y < 0 ||
		    m_display.color_depth == 0u || m_display.color_depth > GameDisplay::kMaxColorDepth ||
		    color >= (static_cast<u16>(kPaletteBaseColorCount << m_display.color_depth)) ||
		    static_cast<u32>(bounds.x) + bounds.w > kWorldCoordinateLimit ||
		    static_cast<u32>(bounds.y) + bounds.h > kWorldCoordinateLimit) return {};
		return m_world.add_fill_layer(id, depth, bounds, color);
	}

	/// Copia un bitmap indexado a Chip y lo conserva mientras la capa pertenezca a World. La vista
	/// del juego no posee el bloque y `App::~App()` lo libera después de detener DMA/presentación.
	[[nodiscard]] Ref<scene::Layer> add_bitmap_background(const char* id, u8 depth,
						      Span<const u8> pixels, u16 width,
						      u16 height, u16 row_bytes = 0u) {
		if (!m_memory.valid() || m_shutdown || id == nullptr || pixels.empty() ||
		    m_bitmap_owner_count >= kMaxBitmapOwners || width == 0u || height == 0u ||
		    width > kWorldCoordinateLimit) return {};
		const u16 stride = row_bytes == 0u ? width : row_bytes;
		const usize bytes = static_cast<usize>(stride) * height;
		if (stride < width || pixels.size() < bytes || bytes > kSizeLimit) return {};
		auto owner = m_memory->chip().template reserve<TextureTag>(static_cast<u32>(bytes), kBitmapAlignmentBytes);
		if (!owner.valid()) return {};
		for (usize i = 0u; i < bytes; ++i) owner.view[i] = pixels[i];
		graphics::BitmapView<eng::TextureTag> bitmap {};
		bitmap.planes = owner.mem_view();
		bitmap.width = width;
		bitmap.height = height;
		bitmap.row_bytes = stride;
		bitmap.plane_count = 1u;
		bitmap.layout = graphics::PlaneLayout::Contiguous;
		const auto layer = m_world.add_bitmap_layer(id, depth, bitmap);
		if (!layer.valid()) {
			m_memory->chip().release(owner);
			return {};
		}
		m_bitmap_owners[m_bitmap_owner_count++] = static_cast<decltype(owner)&&>(owner);
		return layer;
	}
	[[nodiscard]] Ref<scene::Layer> add_bitmap_background(const char* id, u8 depth,
						      ByteView<TextureTag> pixels, u16 width,
						      u16 height, u16 row_bytes = 0u) {
		return add_bitmap_background(id, depth, pixels.raw(), width, height, row_bytes);
	}
	[[nodiscard]] bool world_materialization_ok() const noexcept { return m_world_materialization_ok; }
	/// Materializa las capas Fill desde sus coordenadas de mundo, aplicando cámara y viewport.
	/// `App` lo ejecuta antes de `Game::render`; se puede repetir tras cambiar el contenido del mundo.
	[[nodiscard]] bool draw_world_backgrounds() {
		if (!m_scene.valid()) return false;
		m_world_materialization_ok =
			materialize_world_layers(m_world, m_display.width, m_display.height, screen());
		return m_world_materialization_ok;
	}

	/// **Mundo retenido** del juego: sus capas Fill se materializan con la cámara antes de render.
	/// Capas de actores/tilemaps se conservan para sus caminos específicos.
	[[nodiscard]] scene::World<GameDisplay::kWorldLayerCapacity>& world() noexcept { return m_world; }
	[[nodiscard]] const scene::World<GameDisplay::kWorldLayerCapacity>& world() const noexcept { return m_world; }

	/// **Construye y posee un mundo de juego** (`TilemapWorld` u otro motor de capacidad
	/// fija/de tamaño de compilación) (§7.1): el juego no declara ni posee el objeto motor,
	/// solo guarda un `Ref<WorldT>` al devuelto. El almacenamiento vive en **`.data` estático
	/// por tipo** (`detail::OwnedWorldStorage<WorldT>`, sin heap ni pila: un `TilemapWorld`
	/// de Caverna mide ~99 KB y no cabe en la pila del `App`); el `App` construye el objeto,
	/// gestiona su vida (destruye el anterior/el suyo en `~App`) y lo expone. `WorldT` debe
	/// ser construible por defecto y `noexcept`. Un solo `App` por tipo de mundo a la vez.
	/// \tparam WorldT tipo concreto del mundo (p. ej. `eng::TilemapWorld<...>`).
	/// \return referencia al mundo propiedad del `App`, viva hasta su destrucción o hasta otro `own_world`.
	template <class WorldT>
	[[nodiscard]] WorldT& own_world() noexcept {
		destroy_owned_world();
		void* const ptr = static_cast<void*>(detail::OwnedWorldStorage<WorldT>::bytes);
		m_owned_world_destroy = [](void* p) noexcept { static_cast<WorldT*>(p)->~WorldT(); };
		m_owned_world_ptr = ptr;
		return *::new (ptr) WorldT;
	}

	/// Destruye el mundo propiedad de `own_world()` si existe (idempotente).
	void destroy_owned_world() noexcept {
		if (m_owned_world_destroy != nullptr && m_owned_world_ptr != nullptr) {
			m_owned_world_destroy(m_owned_world_ptr);
		}
		m_owned_world_destroy = nullptr;
		m_owned_world_ptr = nullptr;
	}

	/// **Construye y posee un objeto grande de juego** (`LevelPresenter`,
	/// `PagedLevelPresenter`, mundo…). Usa RAM CPU Fast/Slow si el `MemoryConfig` la aporta;
	/// si no (A500 base sin add-on Slow), cae a almacén estático BSS por tipo (`Ref<T>` en el
	/// juego). Nunca pila ni heap. El `App` destruye/libera el objeto anterior/al salir.
	/// \tparam T tipo concreto del objeto.
	/// \return referencia observadora (`Ref`, anulable si no cabe).
	template <class T>
	[[nodiscard]] eng::Ref<T> own() noexcept {
		destroy_owned_cpu();
		void* ptr = nullptr;
		MemoryKind kind = MemoryKind::Any;
		if (m_memory.valid()) {
			const auto block = eng::fast_or_slow<detail::OwnedCpuTag>(*m_memory, sizeof(T),
										   alignof(T));
			if (block.valid()) {
				ptr = static_cast<void*>(block.view.data());
				kind = block.kind;
			}
		}
		if (ptr == nullptr) {
			ptr = static_cast<void*>(detail::OwnedCpuFallback<T>::bytes);
		}
		m_owned_cpu_ptr = ptr;
		m_owned_cpu_kind = kind;
		m_owned_cpu_destroy = [](void* p) noexcept { static_cast<T*>(p)->~T(); };
		return eng::Ref<T> {*::new (ptr) T};
	}

	/// Destruye y libera el objeto de `own<T>()` si existe (idempotente).
	void destroy_owned_cpu() noexcept {
		if (m_owned_cpu_ptr != nullptr) {
			if (m_owned_cpu_destroy != nullptr) m_owned_cpu_destroy(m_owned_cpu_ptr);
			if (m_memory.valid()) {
				if (m_owned_cpu_kind == MemoryKind::Fast) {
					m_memory->fast().release(m_owned_cpu_ptr);
				} else if (m_owned_cpu_kind == MemoryKind::Slow) {
					m_memory->slow().release(m_owned_cpu_ptr);
				} else if (m_owned_cpu_kind == MemoryKind::Chip) {
					m_memory->chip().release(m_owned_cpu_ptr);
				}
			}
		}
		m_owned_cpu_ptr = nullptr;
		m_owned_cpu_destroy = nullptr;
		m_owned_cpu_kind = MemoryKind::Any;
	}

	/// **Escenario bitmap plano propiedad del `App`** (§7.1): el juego configura
	/// `app.bitmap_stage().config()/hud_config()` y llama `begin(app, plan)`; el `App`
	/// posee el motor (`FlatScrollLayer`), lo arranca/registra y lo conduce por frame. El
	/// juego no declara ni posee el objeto motor; conserva un `Ref` si lo necesita.
	[[nodiscard]] playfield::BitmapStage<Backend>& bitmap_stage() noexcept { return m_owned_bitmap_stage; }
	[[nodiscard]] const playfield::BitmapStage<Backend>& bitmap_stage() const noexcept {
		return m_owned_bitmap_stage;
	}

	/// **Registra una capa de scroll** (`playfield::ScrollLayer<Backend>` — p. ej.
	/// `StripScrollLayer` o `XlimitedScrollLayer`): `App` la **arranca** con su memoria (bloques
	/// **tageados** por banco) y su backend, y la **conduce por frame**; el juego no ve el compositor,
	/// los buffers ni los registros. `false` si no cabe o el arranque falla. Llamar desde `init(App&)`.
	/// \param layer  la capa de scroll (la **posee** el juego; el `App` solo la conduce).
	/// \return `true` si quedó registrada y arrancada; `false` si no cabe o `begin` falló.
	[[nodiscard]] bool add_scroll_layer(eng::playfield::ScrollLayer<Backend>& layer) noexcept {
		if (m_scroll_count >= kMaxScrollLayers) return false;
		if (!layer.begin(m_backend.memory_manager(), m_backend)) return false;
		m_scroll_layers[m_scroll_count++] = layer;
		return true;
	}
	/// Registra una capa de scroll que representa un nivel ya abierto. El
	/// presenter/nivel debe implementar `playfield::ScrollLayer<Backend>`; este
	/// alias mantiene el vocabulario de nivel sin duplicar el registro.
	/// \param layer capa de nivel que sobrevive al `App`.
	/// \return `false` si no cabe en la tabla fija de capas.
	[[nodiscard]] bool add_level(eng::playfield::ScrollLayer<Backend>& layer) noexcept {
		return add_scroll_layer(layer);
	}
	/// Registra un `LevelPresenter` propietario de `Level`+`XlimitedScene`. El
	/// `App` solo conduce la capa; el presenter y sus assets deben sobrevivir al
	/// `App`.
	/// \tparam SC constantes de geometría del scroll.
	/// \param presenter presenter ya abierto y configurado.
	/// \return `false` si no cabe o el arranque falla.
	template <eng::playfield::ScrollConsts SC>
	[[nodiscard]] bool add_level(eng::playfield::LevelPresenter<SC, Backend>& presenter) noexcept {
		return add_scroll_layer(presenter);
	}

	[[nodiscard]] u8 scroll_layer_count() const noexcept { return m_scroll_count; }

	/// **Registra una pasada de sprites** (`SpritePass<Backend>`, p. ej.
	/// `scene::SpriteDirectorPass`): el `App` la arranca y la conduce **antes** que las
	/// capas de scroll, de modo que sus placements HW y su plan de BOB/CPU estén listos
	/// cuando la escena componga el frame. **No es una capa visual**: no define z-order
	/// ni playfield; la representación (HW/BOB/CPU) la decide el `SpriteDirector` y la
	/// prioridad frente a playfields es `SpriteHint::sprite_priority` por actor.
	/// \param pass  pasada de sprites (la **posee** el juego; el `App` solo la conduce).
	/// \return `true` si quedó registrada y arrancada.
	[[nodiscard]] bool add_sprite_pass(eng::scene::SpritePass<Backend>& pass) noexcept {
		if (m_sprite_pass_count >= kMaxSpritePasses) return false;
		if (!pass.begin(m_backend.memory_manager(), m_backend)) return false;
		m_sprite_passes[m_sprite_pass_count++] = pass;
		return true;
	}
	[[nodiscard]] u8 sprite_pass_count() const noexcept { return m_sprite_pass_count; }

	/// **Registra una capa de scroll con su rol y colocación** (planner §7): además de arrancarla y
	/// conducirla, la **añade al plan de escena** del `App`, del que sale la **estrategia** de
	/// composición. El **camino manual** (`add_scroll_layer(layer)`, sin rol) sigue disponible.
	[[nodiscard]] bool add_scroll_layer(eng::playfield::ScrollLayer<Backend>& layer,
					    eng::scene::LayerRole role,
					    eng::scene::LayerPlacement placement) noexcept {
		if (!add_scroll_layer(layer)) return false;
		(void)m_scene_plan.add(role, placement);
		return true;
	}
	/// **Elige el motor del `ladder` que encaja** con la geometría cargada `g` (caso runtime/editor,
	/// §7) y lo **registra** (lo arranca y lo conduce como `add_scroll_layer`). `false` si ninguna
	/// geometría del registro coincide o el arranque falla. El camino manual sigue igual.
	/// \param ladder  registro de motores NTTP con su geometría (`ScrollLadder`).
	/// \param g       geometría cargada en runtime (p. ej. de un editor).
	/// \return `true` si algún motor del `ladder` coincide y arrancó.
	template <class Ladder>
	[[nodiscard]] bool pick_scroll_engine(Ladder& ladder,
					      const eng::playfield::RuntimeScrollGeometry& g) noexcept {
		auto picked = ladder.pick(g);
		return picked.valid() && add_scroll_layer(*picked);
	}

	/// **Estrategia de composición** deducida del plan de escena registrado (`Single`/`Dpf`/`Bands`).
	[[nodiscard]] eng::scene::SceneStrategy scene_strategy() const noexcept {
		return m_scene_plan.strategy();
	}
	/// Plan de escena formado por las capas de scroll registradas con rol.
	[[nodiscard]] const auto& scene_plan() const noexcept { return m_scene_plan; }

	/// **Deriva el `RasterLayout` de la escena** del plan + las **vistas de banda** de las capas
	/// registradas (cada capa declara `band_view_count()`/`band_view()`; ver `ScrollLayer`). El
	/// juego **no monta el layout**: declara capas con rol y el `App` lo compone — con
	/// `present_layout(out)` el `App` lo materializa y toma el display. `false` si faltan vistas
	/// para las capas del plan o la estrategia no tiene mapeo (`Empty`/`Unsupported`).
	[[nodiscard]] bool scene_layout(eng::scene::RasterLayout& out) noexcept {
		eng::playfield::PlayfieldHardwareView views[kMaxScrollLayers * 2u] {};
		eng::usize n = 0u;
		for (eng::u8 i = 0u; i < m_scroll_count; ++i) {
			const eng::u8 c = m_scroll_layers[i]->band_view_count();
			for (eng::u8 v = 0u; v < c && n < kMaxScrollLayers * 2u; ++v) {
				views[n] = m_scroll_layers[i]->band_view(v);
				++n;
			}
		}
		// **DPF de una sola capa**: la capa expone 2 vistas (PF1 + PF2) → una banda **dual** (no
		// hace falta declarar dos capas). Es el caso `XlimitedScene` con `dpf` en una capa.
		if (m_scene_plan.count() == 1u && n == 2u) {
			const eng::u16 top = m_scene_plan.layer(0u).placement.top;
			(void)out.add(eng::scene::band_from_dual_view(views[0], views[1], top));
			apply_scene_palette(out);
			return true;
		}
		if (!eng::scene::plan_raster_layout(
			    m_scene_plan,
			    eng::Span<const eng::playfield::PlayfieldHardwareView> {views, n}, out)
			     .has_value()) {
			return false;
		}
		apply_scene_palette(out);
		return true;
	}

	/// Copia la **paleta** del plan de escena (primera capa) a la primera banda del layout, para que
	/// la composición derivada quede completa sin que el juego la fije a mano.
	void apply_scene_palette(eng::scene::RasterLayout& out) noexcept {
		if (out.count() == 0u || m_scene_plan.count() == 0u) {
			return;
		}
		const eng::PaletteWords pal = m_scene_plan.layer(0u).scroll.tilemap.palette;
		if (!pal.empty()) {
			out[0u].palette = pal;
			out[0u].palette_colors = static_cast<eng::u8>(pal.size());
		}
	}

	/// **Compone la pantalla por bandas y toma el display** (`RasterLayout`): el juego aporta las
	/// `Band`s (p. ej. `plan_raster_layout` sobre las vistas de sus capas, o `band_from_view`) y el
	/// `App` **materializa** la copperlist en Chip (**de la que es dueño**) y hace el `takeover`.
	/// Es el camino del split-screen / varios tramos por la fachada: el `App` posee la
	/// composición, no solo la escena de un campo. `false` si no hay bandas, memoria, o el backend
	/// no expone `takeover_display`. Llámalo una vez (en `init`, como `takeover`).
	template <eng::usize N>
	[[nodiscard]] bool present_scene(const eng::scene::Band (&bands)[N]) noexcept {
		return present_scene(eng::Span<const eng::scene::Band> {bands, N});
	}
	[[nodiscard]] bool present_scene(eng::Span<const eng::scene::Band> bands) noexcept {
		if (bands.empty()) {
			return false;
		}
		eng::scene::RasterLayout layout {};
		for (eng::usize i = 0u; i < bands.size(); ++i) {
			(void)layout.add(bands[i]);
		}
		return present_layout(layout);
	}
	/// **Materializa y muestra una `RasterLayout` ya construida** (p. ej. por `plan_raster_layout`)
	/// y hace el `takeover`. La copperlist la posee el `App`. El juego que prefiere declarar el
	/// layout entero (varios tramos con geometría propia) usa esta forma.
	[[nodiscard]] bool present_layout(const eng::scene::RasterLayout& layout) noexcept {
		if (!m_scene_copper.valid()) {
			auto& mem = m_memory.valid() ? *m_memory.get() : m_backend.memory_manager();
			m_scene_copper = mem.chip().template reserve<eng::CopperTag>(kSceneCopperWords, 16u);
			if (!m_scene_copper.valid()) {
				return false;
			}
		}
		if constexpr (requires(Backend& backend, eng::ChipView<eng::CopperTag> list) {
			      backend.takeover_display(list);
		      }) {
			const eng::Bytes<eng::CopperTag> slice = m_scene_copper.view;
			eng::copper::SchedulerT<false> sched {eng::Block<eng::CopperTag> {slice, m_scene_copper.kind}};
			if (!layout.materialize(sched)) {
				return false;
			}
			sched.end();
			if (!sched.ok()) {
				return false;
			}
			// Validación de la lista declarativa (capa 2 de `COHERENCIA_DE_SETUP.md`): END,
			// registros escribibles (OCS, el perfil con el que `start()` compone) y orden
			// de WAITs. Si el Copper no podría ejecutarla, no se publica.
			if (!eng::setup::check_copper_list(sched).ok()) {
				return false;
			}
			m_backend.takeover_display(sched.chip_view());
			return true;
		} else {
			return false;
		}
	}

	/// **Tramos de banda** del plan de escena (para rutar objetos/dibujos con
	/// `BobLayer::emit_banded`/`for_each_band_part`): deriva el layout de bandas (`plan_bands`) sobre
	/// el alto del display. Devuelve cuántas bandas escribió (`0` si el plan no es de bandas).
	/// \param out  búfer de tramos a rellenar (`Span<BandSpan>`); se escriben los primeros `N`.
	/// \return nº de tramos escritos (`0` si no hay plan de bandas).
	[[nodiscard]] eng::u16 scene_bands(eng::Span<eng::scene::BandSpan> out) const noexcept {
		const auto r = eng::scene::plan_bands(m_scene_plan.layers(),
						      static_cast<eng::u16>(m_display.height), out);
		return r.has_value() ? *r : 0u;
	}

	/// **Emite los BOBs por banda del `App`** (`BobLayer::emit_banded`/`FastBobLayer::emit_banded`):
	/// usa los tramos del plan de escena (o el **display completo** si no hay plan de bandas) y los
	/// `targets`/`fine` por banda que aporta la composición. Añade los blits al plan del frame
	/// (se ejecutan en el `present()`); devuelve cuántos actores se dibujaron.
	template <class Bobs>
	[[nodiscard]] eng::u16 emit_bobs_banded(Bobs& layer,
						eng::Span<const eng::graphics::BobTarget> targets,
						eng::Span<const eng::u8> fine = {}) {
		eng::scene::BandSpan bands[8] {};
		eng::u16 n = scene_bands(eng::Span<eng::scene::BandSpan> {bands, 8u});
		if (n == 0u) { // sin plan de bandas: una banda a pantalla completa
			bands[0] = eng::scene::BandSpan {0u, static_cast<eng::u16>(m_display.height),
							 eng::scene::LayerRole::Foreground};
			n = 1u;
		}
		return emit_bobs_banded(layer, eng::Span<const eng::scene::BandSpan> {bands, n},
					targets, fine);
	}
	/// Igual, pero con los **tramos de banda explícitos** (para el juego que compone sus propias
	/// bandas, p. ej. con `present_layout`/`plan_bands` sin capas de scroll registradas).
	template <class Bobs>
	[[nodiscard]] eng::u16 emit_bobs_banded(Bobs& layer,
						eng::Span<const eng::scene::BandSpan> bands,
						eng::Span<const eng::graphics::BobTarget> targets,
						eng::Span<const eng::u8> fine = {}) {
		return layer.emit_banded(m_plan, bands, targets, fine);
	}

	/// **Planner (actores)**: emite los actores del `world()` al plan del frame con el clip y
	/// el destino del contexto de dibujo de la escena ligada. Devuelve cuántos se dibujaron.
	/// Llámalo antes de `present()`. Los actores se dibujan sobre el fondo Fill; las capas de
	/// playfield/tilemap todavía esperan su driver de materialización.
	/// \return nº de actores emitidos al plan del frame (`0` si no hay escena ligada).
	eng::u16 draw_world() {
		if (!m_scene.valid()) {
			return 0u;
		}
		playfield::DrawTarget target = m_scene.get()->draw_target(&m_plan);
		const eng::Box b = target.box();
		return m_world.emit(m_plan,
				    eng::Span<const graphics::BobTarget> {&target.bob_target(), 1u},
				    graphics::DirtyRect {b.x, b.y, static_cast<eng::s16>(b.w),
							 static_cast<eng::s16>(b.h)});
	}

	/// **Servicios de hardware** (`app.device()`): memoria, Blitter, Copper, raster. Es la vía
	/// canónica para el hardware; el juego simple lo ignora. Ver `ROADMAP_API_COHERENCE.md` (F2).
	[[nodiscard]] Device<Backend> device() noexcept { return Device<Backend> {m_backend, m_scene}; }

	/// **Toma el control del display** mostrando el buffer 0 de la escena ligada (una vez, en
	/// `init`). Es lo que instala la copperlist del camino planar (`Scene` + `DrawTarget`);
	/// sin él, `present()`/`commit()` no tienen lista sobre la que parchear `BPLxPT`. No hace
	/// nada si no hay escena (el modo copper-chunky se instala con su propio efecto).
	void takeover() {
		if (m_scene.valid()) {
			m_scene.get()->takeover(m_backend);
		}
	}

	/// **Fine-scroll horizontal del playfield**: valor de **retardo de `BPLCON1`** (0..15
	/// color-clocks) escrito tal cual en ambos nibbles (PF1/PF2), como el `main.c` de
	/// referencia. Desplaza TODO el fondo de la escena (la imagen), no los objetos ya
	/// dibujados en el framebuffer. Un juego que quiera mover el fondo por seno lo llama por
	/// frame. El valor se **aplica en el VBlank siguiente** (en `on_vblank`), de modo que el
	/// cambio de `BPLCON1` entra con el haz arriba y no parte ninguna scanline a media
	/// pantalla. `false` si la escena no expone el slot (p. ej. composición sin etapa
	/// `display`).
	[[nodiscard]] bool set_fine_scroll(u8 pixels) {
		if (!m_scene.valid() || !m_scene.get()->fine_scroll_patch_valid()) {
			return false;
		}
		m_fine_scroll_request = static_cast<u8>(pixels & 0x0fu);
		m_fine_scroll_pending = true;
		return true;
	}
	[[nodiscard]] u8 fine_scroll() const noexcept { return m_fine_scroll_request; }

	/// **Pulso de paleta portable**: durante `frames` frames, los índices `[first, first+count)`
	/// se acercan a `peak_color` (RGB444 `0x0RGB`) con fuerza decreciente y luego vuelven a su
	/// color base de `GameDisplay::palette`. El juego pide el efecto (p. ej. flash al romper un
	/// ladrillo) y el core decide cómo aplicarlo en cada máquina: en Amiga escribe `COLORxx` en
	/// el VBlank siguiente (sin tocar la copperlist ni el Blitter); otros backends usarán su
	/// registro/CRAM/paleta por CPU. No usa memoria ni añade trabajo de blitter.
	/// \param first       primer índice de paleta (0..31).
	/// \param count       nº de índices consecutivos (1..32-first).
	/// \param peak_color  color RGB444 `0x0RGB` del pico.
	/// \param frames      duración en frames (1..255; el último frame restaura el color base).
	/// \return `false` si el rango/duración es inválido.
	[[nodiscard]] bool pulse_palette(u8 first, u8 count, u16 peak_color, u8 frames) noexcept {
		if (count == 0u || frames == 0u ||
		    static_cast<u16>(first) + static_cast<u16>(count) > 32u) {
			return false;
		}
		m_pulse_first = first;
		m_pulse_count = count;
		m_pulse_color = static_cast<u16>(peak_color & 0x0fffu);
		m_pulse_total = frames;
		m_pulse_frames = frames;
		m_pulse_active = true;
		return true;
	}

	/// **Efectos portables por frame**: el juego pide cambios que se aplican en el VBlank
	/// siguiente (fase del degradado de fondo → color cycling por banda). El core los resuelve
	/// parcheando la lista ya materializada (Amiga: palabra de dato del MOVE de color) o
	/// recalculando paleta; si el backend no puede, se omite sin error. No consume heap ni
	/// añade trabajo de blitter.
	/// \param fx  instantánea de efectos por frame (solo campos válidos).
	/// \return `true` (la petición queda armada; se aplica en el próximo VBlank).
	[[nodiscard]] bool set_frame_effects(const FrameEffects& fx) noexcept {
		if (fx.bar_count > FrameEffects::kMaxBars) {
			return false;
		}
		for (u8 i = 0u; i < fx.bar_count; ++i) {
			const PaletteBar& b = fx.bars[i];
			if (b.count != 0u && (b.count < 2u || b.first >= 32u ||
					      static_cast<u16>(b.first) + b.count > 32u)) {
				return false;
			}
		}
		const PaletteTint& t = fx.tint;
		if (t.count != 0u && (t.first >= 32u || static_cast<u16>(t.first) + t.count > 32u ||
				      t.strength > 16u)) {
			return false;
		}
		m_fx_request = fx;
		m_bg_phase = fx.background_phase;
		m_bg_phase_pending = true;
		m_fx_pending = true;
		return true;
	}

	/// **Capacidades de efectos del frontend** (portables): el juego puede consultarlas para
	/// degradar calidad opcional; el core ya resuelve cada intención con su política.
	[[nodiscard]] EffectCaps effect_caps() const noexcept {
		if constexpr (requires(const Backend& b) { b.effect_caps(); }) {
			return m_backend.effect_caps();
		} else {
			EffectCaps c {};
			if constexpr (requires(Backend& b, u8 i, u16 v) { b.set_color(i, v); }) {
				c.palette_patch = true;
			}
			return c;
		}
	}

	/// **Registra una capa de fondo portable** (`BackgroundLayer`): el juego conserva el objeto
	/// (miembro estático, sin heap) y avanza su `scroll_x`; el core la dibuja antes de la escena
	/// con la estrategia resuelta (hoy: copia de ventana por Blitter/CPU para `CpuBlit` y
	/// `HardwareFineScroll`; `SplitPlayfield` DPF queda pendiente de takeover de display).
	/// Capacidad fija de 4 capas; `false` si está llena o la capa no es válida.
	[[nodiscard]] bool add_background_layer(BackgroundLayer& layer) noexcept {
		if (m_bg_layer_count >= kMaxBackgroundLayers || !layer.valid()) {
			return false;
		}
		m_bg_layers[m_bg_layer_count++] = Ref<BackgroundLayer> {layer};
		return true;
	}

	/// **Ejecuta las capas de fondo registradas** en el plan del frame actual; devuelve cuántas
	/// se dibujaron. Debe llamarse antes de las primitivas de primer plano y de `present()`.
	[[nodiscard]] u8 draw_background_layers() noexcept {
		if (!m_scene.valid() || m_bg_layer_count == 0u) {
			return 0u;
		}
		Screen s = screen();
		u8 drawn = 0u;
		for (u8 i = 0u; i < m_bg_layer_count; ++i) {
			const BackgroundLayer& layer = *m_bg_layers[i];
			if (!layer.valid()) {
				continue;
			}
			const BackgroundPlan plan = resolve_background_layer(layer, effect_caps(), 0u);
			if (plan.strategy == BackgroundStrategy::SplitPlayfield) {
				continue; // DPF necesita takeover de display propio (pendiente)
			}
			if (plan.strategy == BackgroundStrategy::None) {
				continue;
			}
			const Box dst {0, layer.y, layer.view_w, layer.view_h};
			if (s.bitmap(layer.bitmap.view(), dst, layer.source_x(), layer.source_shift())) {
				++drawn;
			}
		}
		return drawn;
	}

	/// **Contexto de dibujo del frame** (buffer activo + plan del frame + racha de blits en
	/// streaming, `Screen::stamp`/`clear_now`). Válido hasta `present`.
	[[nodiscard]] Screen screen() noexcept {
		if (!m_scene.valid()) {
			return Screen {};
		}
		BlitStream stream {};
		if constexpr (requires(Backend& b, graphics::BlobOp o) {
				      b.blitter_blob_run_begin(o, u16{}, u16{}, s16{}, s16{}, s16{}, s16{});
			      }) {
			stream.ctx = this;
			stream.begin = &App::stream_begin;
			stream.one = &App::stream_one;
			stream.end = &App::stream_end;
		}
		return Screen {m_scene.get()->draw_target(&m_plan), stream,
			       Presenter {this, &App::present_thunk}};
	}

	/// Indice del **buffer trasero** que `screen()` esta dibujando (0/1 con doble buffer).
	/// Permite publicaciones **por buffer** (p. ej. reponer una banda cuando la copia de ese
	/// buffer quedo vieja) sin escribir en el buffer que el Copper muestra en ese momento.
	[[nodiscard]] u8 screen_buffer_index() const noexcept {
		return m_scene.valid() ? m_scene.get()->back_index() : 0u;
	}

	/// **Publica el frame**: ejecuta el plan de Blitter (si el backend lo soporta) y commitea la
	/// escena (swap de `BPLxPT`). Para el modo copper-chunky el juego usa su `CopperChunkyLayer`.
	///
	/// Si `set_async_present(true)` y el backend soporta la vía IRQ
	/// (`execute_frame_plan_async`, `BLITTER_INTENT_QUEUE.md` §6 vía I), los trabajos se lanzan y
	/// la **IRQ de fin de blit encadena el resto**, dejando la CPU libre. El `commit` (swap de
	/// `BPLxPT`) y el vaciado del `FramePlan` se hacen **al inicio del frame siguiente**, cuando
	/// la cadena ya terminó (`begin_async_frame`): así el frame mostrado está completo (sin
	/// tearing) y el plan no se reutiliza con la cadena viva.
	void present() {
		// El informe de presupuesto se reconstruye de forma perezosa al leerlo (`frame_budget`),
		// no en cada `present`: ahorra un recorrido O(N) por frame en juegos que no lo consultan.
		if (m_async_present) {
			if constexpr (requires(Backend& b, const graphics::FramePlan& p) {
					      b.execute_frame_plan_async(p);
				      }) {
				if (m_plan.ok()) {
					m_async_launched = m_backend.execute_frame_plan_async(m_plan);
				}
			}
			if (!m_async_launched) {
				// Sin vía async (plan vacío o backend sin soporte): cae al camino síncrono.
				present_sync();
			}
			return;
		}
		present_sync();
	}

	/// Camino **síncrono**: ejecuta el plan y commitea en el mismo punto (esperas activas). Es el
	/// defecto de baja latencia. Los **avisos** de la cadena (`Screen::notify`) se publican al
	/// terminar la ejecución (el `execute_frame_plan` espera al último blit): en orden, como
	/// `MsgType::IntentDone`, de modo que el contrato del ticket no depende del modo de present.
	void present_sync() {
		bool executed = false;
		if constexpr (requires(Backend& b, const graphics::FramePlan& p) { b.execute_frame_plan(p); }) {
			if (m_plan.ok()) {
				executed = m_backend.execute_frame_plan(m_plan);
			}
		}
		if (executed) {
			for (u8 i = 0u; i < m_plan.notify_count(); ++i) {
				on_chain_notify(this, m_plan.notify(i).ticket);
			}
		}
		if (m_scene.valid()) {
			m_scene.get()->commit();
		}
		m_plan.clear();
	}

	/// **Inicio del frame en modo async**: espera a que la cadena del frame anterior termine,
	/// publica el frame ya dibujado (`commit`) y vacía el `FramePlan` para el frame nuevo. Lo
	/// llama el motor **antes de `game.render`** (`Adapter::render`); en modo síncrono no hace
	/// nada (el `present_sync` ya commitea y limpia).
	void begin_async_frame() {
		if (!m_async_present) {
			return;
		}
		if constexpr (requires(Backend& b) { b.frame_plan_async_wait(); }) {
			if (m_async_launched) {
				m_backend.frame_plan_async_wait();
				if (m_scene.valid()) {
					m_scene.get()->commit();
				}
				m_async_launched = false;
			}
		}
		m_plan.clear();
	}

	/// **Modo asíncrono** de publicación (vía IRQ de blit). `true` = el `present()` lanza los
	/// trabajos y la IRQ los encadena (CPU libre); `false` (defecto) = ejecución síncrona.
	/// El motor espera la cadena y commitea al inicio del frame siguiente (`begin_async_frame`),
	/// así que el juego puede escribir el plan normalmente cada frame.
	///
	/// Toma el **slot exclusivo** de la IRQ de blit para el feeder: desactiva el servicio de
	/// fondo del bucle por defecto (`BackgroundBlitterService`, `engine.hpp`), que si no
	/// ocuparía el slot y el modo async fallaría al instalarse (silencioso, vía sync).
	void set_async_present(bool on) noexcept {
		m_async_present = on;
		if (on) {
			m_engine.set_blit_service_enabled(false);
			// Los avisos de la cadena (`Screen::notify`) se publican como `MsgType::IntentDone`
			// en el puerto del juego; el callback corre en la ISR (solo hace `port.post`).
			if constexpr (requires(Backend& b) {
					      b.set_blit_chain_notify(nullptr, nullptr);
				      }) {
				m_backend.set_blit_chain_notify(&App::on_chain_notify, this);
			}
		}
	}
	[[nodiscard]] bool async_present() const noexcept { return m_async_present; }

	/// **Estadísticas de la cadena de blits async** (`set_async_present(true)`): contadores
	/// acumulados del feeder por IRQ de fin de blit, para el HUD de depuración de la demo. Cero
	/// si el backend no las expone (backend sin vía async). El juego no nombra el backend.
	struct AsyncStats {
		u32 launches = 0; ///< cadenas lanzadas (una por `present` async)
		u32 runs = 0;     ///< rachas de estado fijo (`BlobBatch`) arrancadas en la cadena
		u32 submits = 0;  ///< trabajos programados dentro de la ISR
		u32 irqs = 0;     ///< IRQs de fin de blit atendidas
		u32 ends = 0;     ///< cadenas cerradas
	};
	[[nodiscard]] AsyncStats async_stats() const noexcept {
		AsyncStats s {};
		if constexpr (requires(Backend& b) {
				      b.blit_async_launches();
				      b.blit_async_runs();
				      b.blit_async_submits();
				      b.blit_async_irqs();
				      b.blit_async_ends();
			      }) {
			s.launches = Backend::blit_async_launches();
			s.runs = Backend::blit_async_runs();
			s.submits = Backend::blit_async_submits();
			s.irqs = Backend::blit_async_irqs();
			s.ends = Backend::blit_async_ends();
		}
		return s;
	}
	[[nodiscard]] bool shutdown_complete() const noexcept { return m_shutdown; }

private:
	/// Thunk del `Presenter` del `Screen`: publica el frame llamando a `App::present()`.
	/// \param ctx el `App` que inyectó el publicador (contexto opaco del `Presenter`).
	static void present_thunk(void* ctx) noexcept {
		static_cast<App*>(ctx)->present();
	}

	/// Callback de aviso de cadena (**ISR**): publica `IntentDone` con el `ticket`. Solo hace un
	/// `post` al puerto (IRQ-safe); el juego lo drena en su `update`.
	static void on_chain_notify(void* ctx, eng::u32 ticket) noexcept {
		auto* self = static_cast<App*>(ctx);
		eng::os::Msg m {};
		m.type = eng::os::MsgType::IntentDone;
		m.payload.user.a = ticket;
		(void)self->m_port.post(m);
	}

	/// Thunks de la racha de blits en streaming (`BlitStream`): conectan el `Screen` (que no
	/// conoce el backend) con `AmigaBackend::blitter_blob_run_*`. `ctx` = `this`.
	static bool stream_begin(void* ctx, graphics::BlobOp op, u16 words, u16 height, s16 amod,
				 s16 bmod, s16 cmod, s16 dmod) {
		auto* self = static_cast<App*>(ctx);
		if constexpr (requires(Backend& b, graphics::BlobOp o) {
				      b.blitter_blob_run_begin(o, u16{}, u16{}, s16{}, s16{}, s16{}, s16{});
			      }) {
			self->m_backend.blitter_blob_run_begin(op, words, height, amod, bmod, cmod, dmod);
			return true;
		}
		return false;
	}
	static void stream_one(void* ctx, graphics::BlitPtr a, graphics::BlitPtr b, graphics::BlitPtr d, u8 shift) {
		auto* self = static_cast<App*>(ctx);
		if constexpr (requires(Backend& bb, graphics::BlitPtr p) {
				      bb.blitter_blob_run_one(p, p, p, u8{});
			      }) {
			// La racha ya llega tipada (`BlitStream` usa `BlitPtr`): el thunk solo la reenvía al backend.
			self->m_backend.blitter_blob_run_one(a, b, d, shift);
		}
	}
	static bool stream_end(void* ctx) {
		auto* self = static_cast<App*>(ctx);
		if constexpr (requires(Backend& bb) { bb.blitter_blob_run_end(); }) {
			return self->m_backend.blitter_blob_run_end();
		}
		return false;
	}

	static constexpr u16 kPaletteBaseColorCount = 1u;
	static constexpr u8 kPaletteFirstColor = 0u;
	static constexpr u32 kRunIndefinitely = 0xffffffffu;
	static constexpr u8 kMaxBitmapOwners = graphics::FramePlan::kMaxDmaAssets;
	static constexpr u16 kMaxScenes = 8u;
	static constexpr u8 kMaxScrollLayers = 4u;
	static constexpr u8 kMaxSpritePasses = 4u;
	/// Palabras de Copper para la copperlist que **posee** el `App` en el display por bandas
	/// (`present_scene`): cabecera + punteros por tramo/paleta, con holgura.
	static constexpr u32 kSceneCopperWords = 2048u;
	static constexpr u32 kSizeLimit = 0xffffffffu;
	static constexpr u16 kBitmapAlignmentBytes = 16u;
	static constexpr u16 kWorldCoordinateLimit = 0x7fffu;

	/// Conduce las **pasadas de sprites** registradas: compone/refresca actores y
	/// entrega placements + plan de BOB a su host. Se llama **antes** de
	/// `pump_scroll_layers` para que la composición tenga ambos.
	void pump_sprite_passes() noexcept {
		for (u8 i = 0u; i < m_sprite_pass_count; ++i) {
			if (m_sprite_passes[i].valid()) m_sprite_passes[i]->frame(m_backend);
		}
	}

	/// Conduce las capas de scroll registradas por frame (pinta la tira y parchea el Copper). Se
	/// llama tras el `update` del juego, para que este ya haya movido su cámara/scroll.
	void pump_scroll_layers() noexcept {
		for (u8 i = 0u; i < m_scroll_count; ++i) {
			if (m_scroll_layers[i].valid()) m_scroll_layers[i]->frame(m_backend);
		}
	}

	/// Adapta el contrato del engine (`init/update/render(backend, context)`) al del juego
	/// (`init/update/render(App&)`), reenviando el frame y el contexto de fondo.
	struct Adapter {
		App* self = nullptr;
		void init(Backend&, GameContext& ctx) {
			self->m_context = ctx;
			self->m_game.init(*self);
		}
		void update(Backend&, GameContext& ctx) {
			self->m_context = ctx;
			self->m_frame = ctx.frame.frame_index;
			// Snapshot de la entrada del frame anterior: los hooks `before_update` sondean la
			// entrada actual justo después y el juego puede consultar flancos (`any_pressed`...).
			self->m_input.begin_frame();
			// **Ganchos de frame** (S/P): antes de la lógica (p. ej. sondeo de entrada D).
			if (self->m_frame_hooks.before_update != nullptr) {
				self->m_frame_hooks.before_update(self->m_frame_hooks.ctx);
			}
			// **Audio de juego**: poda voces acabadas y aplica ducking de la música antes de la
			// lógica (una llamada por frame; no-op si el mixer no está inicializado). La música
			// frame-driven se avanza en el hook de VBlank (`on_vblank`).
			if constexpr (requires { self->m_backend.game_audio().update(eng::u32 {}); }) {
				self->m_backend.game_audio().update(ctx.frame.frame_index);
			}
			// Telemetría de frames del MOTOR (igual que los bucles del Engine): el bucle de
			// la fachada es propio, así que si el juego no marca `g_eng_run_status` el
			// contador queda congelado (measure-fps daba 0 fps / 1001,59 campos).
#if defined(ENG_AMIGA)
			eng::debug::mark_frame(eng::debug::g_eng_run_status, ctx.frame.frame_index);
#endif
			// Con escenas en la pila, la superior conduce el frame; sin escenas, el `Game`.
			if (self->m_scene_depth > 0u) {
				SceneSlot& slot = self->m_scenes[self->m_scene_depth - 1u];
				slot.update(slot.obj, *self); // la escena consume `port()` aquí
			} else {
				self->m_game.update(*self); // el juego consume `port()` aquí
			}
			// Primero la pasada de sprites (placements + plan de BOB), después el scroll
			// (que ejecuta el plan de BOB y compone con los placements).
			self->pump_sprite_passes();
			self->pump_scroll_layers();
			if (self->m_frame_hooks.after_update != nullptr) {
				self->m_frame_hooks.after_update(self->m_frame_hooks.ctx);
			}
		}
		void render(Backend&, GameContext& ctx) {
			self->m_context = ctx;
			self->begin_async_frame();
			self->m_world_materialization_ok = true;
			if (self->m_scene.valid())
				self->m_world_materialization_ok = materialize_world_layers(
					self->m_world, self->m_display.width, self->m_display.height,
					self->screen());
			if (self->m_scene_depth > 0u) {
				SceneSlot& slot = self->m_scenes[self->m_scene_depth - 1u];
				slot.render(slot.obj, *self);
			} else {
				self->m_game.render(*self);
			}
			if (self->m_frame_hooks.after_render != nullptr) {
				self->m_frame_hooks.after_render(self->m_frame_hooks.ctx);
			}
		}
	};

	/// Productor del hook de VBlank: sube el contador y publica en el puerto (IRQ-safe).
	static void on_vblank(void* user) noexcept {
		// Corre el **latido del mini-SO** (`os::tick`: avanza el frame, entrada, timers y
		// **tareas de frame**) en la IRQ de VBlank; el juego registra las suyas con
		// `os::set_frame_task`. La **música** la conduce el propio `App` (abajo), no el juego.
		// Solo existe en Amiga.
#if defined(ENG_AMIGA)
		eng::os::tick();
#endif
		auto& self = *static_cast<App*>(user);
		// El **engine conduce la música** (no el juego): avanza el reproductor de audio en el mismo
		// latido de VBlank. Así el juego solo llama a `app.audio().play_music(...)` y no necesita
		// registrar una tarea de frame del mini-SO (ver `ROADMAP_GAME_API.md` §2).
		if constexpr (requires { self.m_backend.audio().update_music(); }) {
			self.m_backend.audio().update_music();
		}
		// **Fine-scroll del playfield**: se aplica aquí, con el haz en VBlank, para que el
		// cambio de `BPLCON1` (que desplaza todo el fondo) entre con la pantalla en blanco y
		// no parta una scanline a media imagen. El juego lo pide con `set_fine_scroll`.
		if (self.m_fine_scroll_pending && self.m_scene.valid()) {
			(void)self.m_scene.get()->set_fine_scroll(self.m_fine_scroll_request);
			self.m_fine_scroll_pending = false;
		}
		// **Pulso de paleta**: se aplica en VBlank; el core escribe los colores con el mecanismo
		// de la máquina (Amiga: registro COLORxx del backend; host/otros: `set_color` si existe).
		if (self.m_pulse_active) {
			const u8 strength = self.m_pulse_frames > 0u
				? static_cast<u8>((static_cast<u16>(self.m_pulse_frames) * 16u) /
						  self.m_pulse_total)
				: 0u;
			for (u8 i = 0u; i < self.m_pulse_count; ++i) {
				const u8 idx = static_cast<u8>(self.m_pulse_first + i);
				const u16 base = self.m_display.palette.color[idx];
				const u16 c = strength == 0u
					? base
					: App::mix444(base, self.m_pulse_color, strength);
				if constexpr (requires(Backend& b) { b.set_color(u8{}, u16{}); }) {
					self.m_backend.set_color(idx, c);
				}
			}
			if (self.m_pulse_frames > 0u) {
				--self.m_pulse_frames;
			} else {
				self.m_pulse_active = false;
			}
		}
		// **Efectos portables por frame**: fase del degradado (parchea las palabras de DATO de
		// las paradas ya materializadas), barras de paleta y tinte (COLORxx del backend). Todo
		// se aplica en VBlank; sin `set_color`/slots se omite sin error.
		if (self.m_fx_pending) {
			const auto setc = [&](u8 idx, u16 color) {
				if constexpr (requires(Backend& b, u8 i, u16 v) { b.set_color(i, v); }) {
					self.m_backend.set_color(idx, color);
				} else {
					(void)idx;
					(void)color;
				}
			};
			// Restaurar los rangos tocados por la instantánea anterior.
			for (u8 i = 0u; i < self.m_fx_applied.bar_count; ++i) {
				const PaletteBar& b = self.m_fx_applied.bars[i];
				for (u8 j = 0u; j < b.count; ++j) {
					const u8 idx = static_cast<u8>(b.first + j);
					setc(idx, self.m_display.palette.color[idx]);
				}
			}
			const PaletteTint& prev_t = self.m_fx_applied.tint;
			for (u8 j = 0u; j < prev_t.count; ++j) {
				const u8 idx = static_cast<u8>(prev_t.first + j);
				setc(idx, self.m_display.palette.color[idx]);
			}
			if (self.m_grad_binding.count != 0u && self.m_scene.valid()) {
				u16* const words = self.m_scene.get()->plan().active_words();
				const graphics::composition::GradientBinding& b = self.m_grad_binding;
				for (u8 i = 0u; i < b.count; ++i) {
					const u8 g = b.slot_group[i];
					const u8 total = b.color_count[g];
					if (total == 0u) {
						continue;
					}
					u16 ph = self.m_bg_phase;
					while (ph >= total) {
						ph = static_cast<u16>(ph - total);
					}
					u16 s = static_cast<u16>(b.slot_stop[i]) + ph;
					if (s >= total) {
						s = static_cast<u16>(s - total);
					}
					words[b.slot[i].data_word()] =
						b.colors[static_cast<u8>(b.color_offset[g] + s)];
				}
			}
			const FrameEffects& fx = self.m_fx_request;
			for (u8 i = 0u; i < fx.bar_count; ++i) {
				const PaletteBar& b = fx.bars[i];
				if (b.count < 2u) {
					continue;
				}
				u16 ph = b.phase;
				while (ph >= b.count) {
					ph = static_cast<u16>(ph - b.count);
				}
				for (u8 j = 0u; j < b.count; ++j) {
					u16 src = static_cast<u16>(j) + ph;
					if (src >= b.count) {
						src = static_cast<u16>(src - b.count);
					}
					setc(static_cast<u8>(b.first + j),
					     self.m_display.palette.color[static_cast<u8>(b.first + src)]);
				}
			}
			const PaletteTint& t = fx.tint;
			if (t.count != 0u && t.strength != 0u) {
				for (u8 j = 0u; j < t.count; ++j) {
					const u8 idx = static_cast<u8>(t.first + j);
					const u16 base = self.m_display.palette.color[idx];
					setc(idx, App::mix444(base, t.color, t.strength));
				}
			}
			self.m_fx_applied = fx;
			self.m_bg_phase_pending = false;
			self.m_fx_pending = false;
		}
		const u32 seq = self.m_vblank_count + 1u;
		self.m_vblank_count = seq;
		// **Una sola fuente de verdad** de la secuencia (`m_vblank_count`). Según la política
		// (`set_frame_sync`), el latido se entrega como mensaje FIFO (`Event`), como latch
		// coherente (`Latch`) o solo se cuenta (`Disabled`). Ver `TIME-001/TIME-010`.
		switch (self.m_frame_sync) {
		case FrameSyncMode::Event: {
			eng::os::Msg msg {};
			msg.type = eng::os::MsgType::VBlank;
			msg.time_stamp = seq;
			self.m_port.post(msg);
			break;
		}
		case FrameSyncMode::Latch:
			self.m_frame_latch.signal(seq);
			break;
		case FrameSyncMode::Disabled:
			break;
		}
	}
	/// Productor de fin de blit: sube el contador y publica `BlitDone` (IRQ-safe).
	static void on_blit_done(App& self, u16) noexcept {
		const u32 seq = self.m_blitdone_count + 1u;
		self.m_blitdone_count = seq;
		eng::os::Msg msg {};
		msg.type = eng::os::MsgType::BlitDone;
		msg.time_stamp = seq;
		self.m_port.post(msg);
	}

	Backend& m_backend;
	Game& m_game;
	Adapter m_adapter {};
	Engine<Backend, Adapter> m_engine;
	eng::Ref<MemoryManager> m_memory {};                 ///< composition root owns configured pools
	graphics::composition::Scene m_owned_scene {};       ///< scene composed and owned by this App
	ui::Pointer m_pointer {};                            ///< puntero de hardware (display)
	/// Estructura DMA del puntero: **Chip** por construcción (el ejecutable de las demos se
	/// carga en Chip) y alineada a 16 para el sprite hardware. Estática: no consume arena de
	/// escena ni desplaza sus asignaciones.
	alignas(16) inline static eng::u8 s_cursor_chip[ui::HardwareCursor::kBytes] {};
	GameDisplay m_display {};
	GameAssets m_assets_view {}; ///< adaptador D de assets ligado al backend (se construye en el ctor).
	SaveStore m_save_view {};    ///< adaptador D de guardado ligado al backend (se construye en el ctor).
	bool m_started = false;
	bool m_shutdown = false;
	bool m_async_present = false;   ///< modo async del `present()` (vía IRQ de blit)
	bool m_async_launched = false;  ///< hay una cadena async en vuelo pendiente de `begin_async_frame`
	bool m_world_materialization_ok = true;
	eng::Block<TextureTag, MemoryKind::Chip> m_bitmap_owners[kMaxBitmapOwners] {};
	u8 m_bitmap_owner_count = 0u;
	eng::Ref<GameContext> m_context {};                 ///< contexto del engine (no propietario)
	eng::os::MsgPort<16> m_port {};                     ///< puerto de mensajes del sistema
	volatile u32 m_vblank_count = 0;                    ///< VBlanks publicados (IRQ)
	volatile u32 m_blitdone_count = 0;                  ///< fines de blit publicados (IRQ)
	FrameSyncMode m_frame_sync = FrameSyncMode::Event;  ///< política de notificación de VBlank
	eng::os::VBlankLatch m_frame_latch {};              ///< latch coherente del modo `Latch`
	eng::Ref<graphics::composition::Scene> m_scene {};  ///< escena del juego (no propietaria)
	scene::World<GameDisplay::kWorldLayerCapacity> m_world {}; ///< mundo retenido (capas + cámaras)
	/// Escenario bitmap plano **propiedad del `App`** (si el juego usa `bitmap_stage()`).
	playfield::BitmapStage<Backend> m_owned_bitmap_stage {};
	/// Estado del mundo propiedad de `own_world()` (el objeto vive en
	/// `detail::OwnedWorldStorage<WorldT>` en `.data`; el `App` gestiona su vida).
	void* m_owned_world_ptr = nullptr;
	void (*m_owned_world_destroy)(void*) noexcept = nullptr;
	/// Objeto grande propiedad de `own<T>()` en banco CPU (Fast/Slow) y su liberación.
	void* m_owned_cpu_ptr = nullptr;
	void (*m_owned_cpu_destroy)(void*) noexcept = nullptr;
	MemoryKind m_owned_cpu_kind = MemoryKind::Any;
	/// Capas de scroll que conduce el `App` (**observadores no propietarios**: las posee el juego).
	eng::Ref<eng::playfield::ScrollLayer<Backend>> m_scroll_layers[kMaxScrollLayers] {};
	u8 m_scroll_count = 0u;
	/// Pasadas de sprites conducidas antes del scroll (poseídas por el juego).
	eng::Ref<eng::scene::SpritePass<Backend>> m_sprite_passes[kMaxSpritePasses] {};
	u8 m_sprite_pass_count = 0u;
	/// Plan de escena de las capas registradas **con rol** (planner §7); su estrategia la da
	/// `scene_strategy()`. El camino manual (sin rol) no lo alimenta.
	eng::scene::ScenePlan<kMaxScrollLayers> m_scene_plan {};
	/// Copperlist del display por bandas (`present_scene`): la **posee** el `App` (bloque Chip).
	eng::Block<eng::CopperTag> m_scene_copper {};
	Input m_input {};                                   ///< entrada del frame (tipo D `eng::Input`).
	graphics::FramePlan m_plan {};
	u32 m_frame = 0;
	FrameHooks m_frame_hooks {}; ///< ganchos de frame opcionales instalados por el arranque D.
	bool m_display_bound_from_scene = false;
	u8 m_fine_scroll_request = 0u;  ///< fine-scroll pedido por el juego (aplica en VBlank)
	bool m_fine_scroll_pending = false;
	u8 m_pulse_first = 0u;          ///< primer índice del pulso de paleta pendiente
	u8 m_pulse_count = 0u;          ///< nº de índices del pulso
	u16 m_pulse_color = 0u;         ///< color RGB444 de pico del pulso
	u8 m_pulse_total = 0u;          ///< duración total del pulso en frames
	u8 m_pulse_frames = 0u;         ///< frames que quedan del pulso
	bool m_pulse_active = false;    ///< hay pulso de paleta pendiente/aplicándose
	u16 m_bg_phase = 0u;            ///< fase pedida para el degradado de fondo
	bool m_bg_phase_pending = false; ///< hay fase de degradado pendiente de aplicar en VBlank
	static constexpr u8 kMaxBackgroundLayers = 4u; ///< Capacidad fija de capas de fondo D.
	Ref<BackgroundLayer> m_bg_layers[kMaxBackgroundLayers] {}; ///< Capas registradas (no propietario).
	u8 m_bg_layer_count = 0u;       ///< Nº de capas de fondo registradas.
	FrameEffects m_fx_request {};   ///< última instantánea pedida de efectos por frame
	FrameEffects m_fx_applied {};   ///< instantánea aplicada (para restaurar barras/tinte)
	bool m_fx_pending = false;      ///< hay efectos por frame pendientes de aplicar en VBlank
	graphics::composition::GradientBinding m_grad_binding {}; ///< slots de las paradas del gradiente

	/// Mezcla dos colores RGB444 con peso `num`/16 (0 = `a`, 16 = `b`).
	[[nodiscard]] static constexpr u16 mix444(u16 a, u16 b, u8 num) noexcept {
		u16 out = 0u;
		for (u8 sh = 0u; sh < 12u; sh = static_cast<u8>(sh + 4u)) {
			const u16 ca = static_cast<u16>((a >> sh) & 0x0fu);
			const u16 cb = static_cast<u16>((b >> sh) & 0x0fu);
			const u16 c = static_cast<u16>((ca * (16u - num) + cb * num) >> 4u);
			out = static_cast<u16>(out | static_cast<u16>(c << sh));
		}
		return out;
	}

	/// Ranura de la pila de escenas: puntero al objeto + thunks (sin vtable ni heap).
	struct SceneSlot {
		void* obj = nullptr;
		void (*enter)(void*, App&) = nullptr;
		void (*exit)(void*, App&) = nullptr;
		void (*update)(void*, App&) = nullptr;
		void (*render)(void*, App&) = nullptr;
	};
	SceneSlot m_scenes[kMaxScenes] {};
	u16 m_scene_depth = 0u;
};

} // namespace eng
