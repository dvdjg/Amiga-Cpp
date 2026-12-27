#pragma once

/// \file backend.hpp
/// Backend Amiga (`eng::amiga::AmigaBackend`) del engine.
///
/// Esta unidad es una pieza didactica: muestra como un backend concreto satisface
/// las necesidades del engine sin contaminar la logica de juego con detalles Amiga.
/// El vocabulario de chipset Amiga vive en `eng/platform/amiga/` y el modelo de capas
/// en docs/engine/architecture/PLATFORM_LAYERS.md.
///
/// Politica actual:
/// - OS-friendly: usa Exec/AllocMem para reservar bloques.
/// - Close-to-the-metal: escribe registros custom cuando hace falta.
/// - Futuro: el backend podra tener modos configurables para usar ROM kernel,
///   takeover completo o una mezcla de ambos.

#include <eng/audio/audio_system.hpp>
#include <eng/audio/game_audio.hpp>
#include <eng/audio/sfx_spec.hpp>
#include <eng/audio/synth_playback_plan.hpp>
#include <eng/api/assets.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/core/util/string_view.hpp>
#include <eng/os/file.hpp>
#include <eng/field/raster.hpp>
#include <eng/graphics/blitter_state.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/graphics/polygon_planes.hpp>
#include <eng/graphics/sprite_collision.hpp>
#include <eng/memory/arena.hpp>
#include <eng/memory/memory_manager.hpp>
#include <eng/platform/amiga/asset_backend.hpp>
#include <eng/res/asset_runtime.hpp>
#include <eng/platform/amiga/blob.hpp>
#include <eng/platform/amiga/blob_batch.hpp>
#include <eng/platform/amiga/paula.hpp>
#include <eng/platform/amiga/memory_profile.hpp>
#include <eng/platform/amiga/backend_types.hpp>

#include <exec/memory.h>
#include <proto/exec.h>

namespace eng::amiga {

/// **Caché de guardado Amiga** (BSS de fondo): `SaveStore` escribe aquí durante el juego y
/// `flush_saves()` persiste al cerrar la sesión, ya con AmigaDOS vivo (`Permit`), porque con el
/// sistema tomado (`Forbid`) no se puede esperar a la tarea de DOS. `save_read` lee del caché o,
/// si el slot aún no se tocó, del fichero; debe llamarse en `prestart` (DOS vivo) o tras una
/// escritura previa. Los ficheros viven en `dh1:save_<nombre>.sav`.
namespace save_detail {
inline constexpr u8 kSlots = 4u;
inline constexpr usize kName = 24u;
inline constexpr usize kData = 528u; // 10 B cabecera SaveStore + 512 B payload + margen
struct Slot {
	char name[kName] {};
	u8 data[kData] {};
	u16 len = 0u;
	bool used = false;
	bool dirty = false;
	bool erased = false;
};
struct Cache {
	Slot slots[kSlots] {};
};
/// Caché única del backend Amiga (compartida entre instancias; el juego tiene un solo backend).
inline Cache& cache() noexcept {
	static Cache c {};
	return c;
}
inline bool same_name(const char* stored, util::StringView name) noexcept {
	usize i = 0u;
	while (i < name.size() && stored[i] != '\0' && stored[i] == name[i]) ++i;
	return i == name.size() && stored[i] == '\0';
}
inline bool make_path(util::StringView name, char (&out)[40]) noexcept {
	constexpr const char* prefix = "dh1:save_";
	constexpr const char* suffix = ".sav";
	usize n = 0u;
	for (usize i = 0u; prefix[i] != '\0'; ++i) out[n++] = prefix[i];
	if (name.size() > 20u || n + name.size() + 5u > sizeof(out)) return false;
	for (usize i = 0u; i < name.size(); ++i) out[n++] = name[i];
	for (usize i = 0u; suffix[i] != '\0'; ++i) out[n++] = suffix[i];
	out[n] = '\0';
	return true;
}
} // namespace save_detail

/// Backend Amiga mínimo.
///
/// Sus responsabilidades actuales son:
/// - reservar bloques base para las arenas del engine;
/// - esperar VBlank;
/// - escribir colores custom simples;
/// - exponer el overlay de debug;
/// - dejar claro donde usamos ROM kernel y donde tocamos hardware directo.
class AmigaBackend : public eng::util::Noncopyable {
public:
	using Profile = HardwareProfile;

	constexpr explicit AmigaBackend(Profile profile = a500_1mb_slow)
		: m_profile(profile) {}
	constexpr AmigaBackend(Profile profile, GameMemoryProfile game_memory)
		: m_profile(profile), m_game_memory(game_memory) {}
	~AmigaBackend();

	/// Inicializacion minima del backend.
	void boot();

	/// Reserva bloques base y los entrega a `MemorySystem`.
	///
	/// Importante: esto no "posee toda la RAM del Amiga". Solo pide al ROM kernel los
	/// bloques solicitados. En modo takeover futuro, esta misma API podra poblarse
	/// con rangos fisicos conocidos sin pasar por Exec.
	[[nodiscard]] bool configure_memory(const MemoryConfig& config);

	/// Preflight y reserva los pools configurados por el composition root. `AvailMem` es una
	/// instantánea del mayor bloque contiguo requerido; `AllocMem` sigue siendo el árbitro final.
	[[nodiscard]] bool configure_game_memory(const GameMemoryProfile& profile) {
		return configure_game_memory(profile, false);
	}

	/// Reserva un perfil elegido para una instantánea automática concreta, sin consultar AvailMem dos veces.
	[[nodiscard]] bool configure_game_memory(const GameMemoryProfile& profile, bool preflighted) {
		m_game_memory = profile;
		const auto& pools = profile.pools;
		if (preflighted) return configure_memory(pools);
		const u32 chip = static_cast<u32>(AvailMem(MEMF_CHIP | MEMF_LARGEST));
		const u32 any = static_cast<u32>(AvailMem(MEMF_ANY | MEMF_LARGEST));
		const u32 fast = static_cast<u32>(AvailMem(MEMF_FAST | MEMF_LARGEST));
		if (!game_memory_fits(pools, chip, any, fast)) return false;
		return configure_memory(pools);
	}

	/// Sondea la máquina y elige un presupuesto inicial editable según Chipset/RAM; en hardware
	/// desconocido usa A500. El composition root puede preferir el overload explícito/custom.
	[[nodiscard]] bool configure_game_memory() {
		hw::HwInfo hardware {};
		(void)hw::probe(hardware);
		const u32 largest_chip = static_cast<u32>(AvailMem(MEMF_CHIP | MEMF_LARGEST));
		const u32 largest_any = static_cast<u32>(AvailMem(MEMF_ANY | MEMF_LARGEST));
		const u32 largest_fast = static_cast<u32>(AvailMem(MEMF_FAST | MEMF_LARGEST));
		const auto preferred = game_memory_for_hardware(hardware);
		m_game_memory = game_memory_fit_available(preferred, largest_chip, largest_any, largest_fast);
		return configure_game_memory(m_game_memory, true);
	}

	/// Libera los bloques reservados con Exec.
	void release_memory();

	/// Espera al comienzo de VBlank leyendo VPOSR directamente.
	///
	/// Firma de un servicio del backend: recibe el contexto por **referencia** y la
	/// línea de raster. Sustituye al par `void (*)(void*, u16) + void*`.
	template <class C>
	using Service = void (*)(C& ctx, u16 vpos);

	/// Almacenamiento de un servicio tipado: el thunk (instanciado por `C`) recupera
	/// la rutina y el contexto. El llamador conserva vivo su contexto.
	struct ServiceSlot {
		void (*thunk)(void* slot, u16 vpos) = nullptr; ///< trampolín que reconstruye e invoca el servicio
		alignas(void*) eng::u8 fn[sizeof(void*)] {};   ///< bytes del funtor (tamaño fijo, ABI de IRQ)
		void* ctx = nullptr;                           ///< contexto del llamador (vivo durante el servicio)
	};

	/// Trampolín C de un servicio: **reconstruye** el `Service<C>` desde los bytes del slot
	/// (sin `std::function`) y lo invoca con `(ctx, vpos)`. Es el `thunk` que fija `fill_slot`.
	template <class C>
	static void service_thunk(void* slot_bytes, u16 vpos) {
		auto* s = static_cast<ServiceSlot*>(slot_bytes);
		Service<C> fn {};
		for (eng::u32 i = 0; i < sizeof(fn); ++i) reinterpret_cast<eng::u8*>(&fn)[i] = s->fn[i];
		fn(*static_cast<C*>(s->ctx), vpos);
	}

	/// Registra un servicio en un `ServiceSlot`: guarda el funtor como **bytes** (tamaño fijo,
	/// apto para el ABI de interrupción) y su contexto. Empareja con `service_thunk<C>`.
	template <class C>
	static void fill_slot(ServiceSlot& slot, Service<C> fn, C& ctx) {
		slot.thunk = &AmigaBackend::service_thunk<C>;
		for (eng::u32 i = 0; i < sizeof(fn); ++i) {
			reinterpret_cast<eng::u8*>(&slot.fn)[i] = reinterpret_cast<const eng::u8*>(&fn)[i];
		}
		slot.ctx = &ctx;
	}

	/// Token para `wait_vblank` (la rutina no se almacena: se pasa al bucle directo).
	template <class C>
	struct DirectToken {
		eng::Ref<C> ctx {};      ///< contexto del llamador (no propietario, anulable)
		Service<C> fn = nullptr; ///< rutina de espera (viaja dentro del token)
	};

	/// Trampolín de `wait_vblank` para el token directo: el funtor viaja EN el token (no en un
	/// slot persistente), así que sólo lo invoca con `(ctx, vpos)`. El contexto se guarda
	/// como `eng::Ref<C>` (observador **no propietario**, anulable) en vez de `C*`.
	template <class C>
	static void direct_thunk(void* token_bytes, u16 vpos) {
		auto* t = static_cast<DirectToken<C>*>(token_bytes);
		t->fn(*t->ctx.get(), vpos);
	}

	/// `task`/`user` son un **hook de tarea ociosa** opcional: se ejecuta repetidamente
	/// mientras la CPU espera (no hay trabajo de juego que hacer). `task` recibe la
	/// **linea de raster actual** (`vpos`) para que adapte su carga. Sirve para avanzar
	/// trabajo de fondo que no debe competir por el bus con el CPU del frame (p. ej.
	/// las tareas de `eng::task::BackgroundQueue` y las fases del C2P). Ver
	/// `Engine::run_frames`.
	template <class C>
	void wait_vblank(Service<C> task, C& ctx) {
		DirectToken<C> token { eng::Ref<C> {ctx}, task };
		wait_vblank_run(&AmigaBackend::direct_thunk<C>, &token);
	}
	void wait_vblank() { wait_vblank_run(nullptr, nullptr); }

	/// Linea de raster actual (VPOSR). Barata; el tick del juego la usa para medir su
	/// presupuesto (cuanto raster consume cada frame).
	u16 current_raster_line() const;

	/// Lee el contador **TOD** (tiempo del dia) de la CIA-A: 24 bits a 50/60 Hz, con el
	/// orden de latch `TODHI -> TODMID -> TODLO` (leer TODHI lo congela). Ver
	/// `eng/core/data/rtc.hpp` y `amiga-bootcamp/01_hardware/common/cia_chips.md`.
	u32 cia_tod_ticks() const;

	/// Tarea opcional que el backend ejecuta mientras **espera al Blitter** (`BBUSY`).
	/// El engine la usa para drenar las tareas de fondo (`eng::task::BackgroundQueue`)
	/// en vez de girar en vacio. Recibe la linea de raster (`vpos`). `nullptr` la apaga.
	template <class C>
	void set_blitter_service(Service<C> task, C& user) {
		fill_slot(m_blitter_slot, task, user);
		install_blitter_service(m_blitter_slot);
	}

	/// Desarma la tarea cooperativa que `wait_blitter()` ejecuta mientras espera. Debe llamarse
	/// antes de destruir el contexto del llamador (el slot no posee ese contexto).
	void clear_blitter_service();

	/// **Politica de espera de VBlank**: `true` (defecto) instala la senal Exec y el bucle
	/// **duerme en `Wait()`** entre frames; `false` mantiene el latido por IRQ pero las
	/// esperas son **activas** (sondeo de `VPOSR`), para demos bajo un SO vivo donde el
	/// libro de exec puede matar el camino de `Wait()`. Ver
	/// `docs/debugging/investigaciones/212-vblank-irq-apagada-por-el-so.md`.
	void set_vblank_sleep(bool on) noexcept { m_vblank_sleep = on; }

	/// `true` si el proceso corre **bajo un SO vivo** (es un AmigaDOS `Process` con CLI,
	/// p. ej. lanzado por el runner/Shell). Junto a `set_vblank_sleep` decide
	/// `vblank_wait_unsafe` (familia 212/DT-011).
	[[nodiscard]] bool runs_under_os() const;

	/// **Configuracion letal** (familia 212/DT-011): espera por `Wait()` bajo un SO vivo
	/// **sin** takeover — el planificador reescribe `INTENA`, apaga el latido y la tarea
	/// duerme para siempre (cuelgue intermitente, PC en el `STOP` del dispatcher).
	/// `Engine::run_frames` la comprueba **al entrar** y, si se cumple, marca `FAILED`
	/// (codigo `0xE212`) en vez de colgar en silencio. Soluciones: `run_frames_polling`
	/// (sondeo), `set_vblank_sleep(false)` (espera activa) o `takeover_system()`.
	[[nodiscard]] bool vblank_wait_unsafe() const;

	/// Instala la IRQ de **VBlank** (nivel 3) y hace que el backend ejecute
	/// `task(user, vpos)` en cada VBlank. Es el **latido del juego**: `Engine` la usa en
	/// modo interrupt-driven para correr `update`/`render` con deadline de un frame,
	/// dejando el bucle principal al trabajo de fondo cooperativo (que la IRQ preempta).
	/// `task` debe ser corta. Devuelve false si ya habia una instalada.
	template <class C>
	[[nodiscard]] bool set_vblank_service(Service<C> task, C& user) {
		if (task == nullptr) return false;
		fill_slot(m_vblank_slot, task, user);
		return install_vblank_service(m_vblank_slot);
	}

	/// Desinstala la IRQ de VBlank (restaura el vector de nivel 3 y `INTENA`).
	void clear_vblank_service();

	/// Servicio de **blit** por IRQ (nivel 3, `BLIT`): `task(user, vpos)` se ejecuta cada
	/// vez que el Blitter termina. Comparte el autovector de nivel 3 con el VBlank, asi
	/// que el backend usa un **unico** handler que despacha por `INTREQR`. Util para
	/// encadenar blits (el handler programa el siguiente) sin *polling* de `BBUSY`.
	template <class C>
	[[nodiscard]] bool set_blit_service(Service<C> task, C& user) {
		if (task == nullptr) return false;
		fill_slot(m_blit_slot, task, user);
		return install_blit_service(m_blit_slot);
	}

	/// Instala la **IRQ de audio** (nivel 4, AUD0..3) y hace que el backend ejecute
	/// `task(user, vpos)` cada vez que una voz de Paula agota su buffer. Es la via del
	/// streaming digital: el servicio reprograma el puntero de la voz (cambio de buffer) y
	/// **no** debe descomprimir (seria demasiado tiempo dentro de la IRQ). Arma `INTENA` de
	/// AUD0..3; el llamador solo habilita el DMA de la voz que usa. Devuelve false si ya habia
	/// una instalada.
	template <class C>
	[[nodiscard]] bool set_audio_service(Service<C> task, C& user) {
		if (task == nullptr) return false;
		if (m_audio.sfx().ready()) return false;
		fill_slot(m_audio_slot, task, user);
		return install_audio_service(m_audio_slot);
	}

	/// Desinstala la IRQ de audio (restaura el vector de nivel 4 e `INTENA`).
	void clear_audio_service();

	/// **Copia asíncrona con notificación**: arranca `blitter_memcpy(wait = false)` y registra
	/// la IRQ **BLIT** para ejecutar `on_done(user, vpos)` cuando el Blitter termina (típico:
	/// `port.post(eng::os::Msg{MsgType::BlitDone, ...})`). El IRQ queda armado (llamar
	/// `clear_blit_service` para desarmarlo). `on_done` **no** captura por lambda: se pasa el
	/// functor + su `user` (el IRQ no puede capturar). Ver
	/// `docs/reference/amiga/techniques/blitter-memcpy.md` (modo asíncrono).
	template <class C>
	[[nodiscard]] bool blitter_memcpy_async(eng::Span<u8> dst, eng::Span<const u8> src, Service<C> on_done,
				  C& user) {
		if (on_done == nullptr) return false;
		if (!blitter_memcpy(dst, src, false)) {
			return false;
		}
		return set_blit_service(on_done, user);
	}

	/// Desinstala el servicio de blit.
	void clear_blit_service();

	/// Activa/desactiva la prioridad del Blitter sobre la CPU (`DMACON` bit 10, BLTPRI,
	/// el "blitter nasty" de OCS). Con `true`, el Blitter NO cede sus slots a la CPU: el
	/// DMA avanza a plena velocidad aunque la CPU tenga trabajo (esta se detiene). Util
	/// para cadenas de blits que deben terminar cuanto antes (p. ej. el C2P encadenado).
	void set_blitter_priority(bool enabled);

	/// Servicio de **espera de Blitter** (`set_blitter_service`), expuesto para que un bucle de
	/// blits propio (p. ej. `OrBlobBatch`) pueda drenar el fondo durante la espera, igual que hace
	/// `wait_blitter()`, en vez de perder esos ciclos en un sondeo activo. `{nullptr, nullptr}` si
	/// no hay ninguno registrado.
	struct BlitWaitService {
		void (*fn)(void*, eng::u16) = nullptr;
		void* user = nullptr;
	};
	[[nodiscard]] BlitWaitService blitter_wait_service() const noexcept;

	/// Arranca un motor de fondo por **timer A de la CIA-A** (IRQ nivel 2). El timer
	/// corre **continuo** a `latch / 709379` s por tic y llama a `task(user, vpos)` en
	/// cada uno (una rebanada corta), de forma independiente al frame. Tambien sirve
	/// como base de un **reloj de tiempo real** (la CIA tiene TOD por hardware). Ver
	/// `BACKGROUND_TASKS.md`.
	template <class C>
	[[nodiscard]] bool background_timer_start(u16 latch, Service<C> task, C& user) {
		if (task == nullptr) return false;
		fill_slot(m_timer_slot, task, user);
		return install_timer_service(latch, m_timer_slot);
	}

	/// Detiene el motor por timer (para el timer, enmascara la CIA y restaura el vector).
	void background_timer_stop();

	/// Escribe un registro COLORxx. `rgb444` usa el formato nativo OCS.
	void set_color(u8 index, u16 rgb444);

	/// **Capacidades de efectos** del backend Amiga para el resolvedor portable: paleta por
	/// frame (COLORxx/slots), paleta por línea (Copper), scroll HW (DPF/fine scroll) y
	/// framebuffer reescribible (bitplanes + Blitter/CPU).
	[[nodiscard]] eng::EffectCaps effect_caps() const noexcept {
		return eng::EffectCaps {true, true, true, true};
	}

	/// Toma el control completo del display y arranca la primera copperlist.
	///
	/// Debe llamarse UNA sola vez, al iniciar la demo (tipicamente desde
	/// `init()`/la primera composicion). Congela el sistema que AmigaDOS dejo
	/// vivo (interrupciones y DMA de exec/graphics/intuition, sprite del
	/// puntero y disco), programa `copper_words` en COP1LC, espera el arranque
	/// de VBlank para que el Copper no parta a media pantalla, y arranca
	/// master+copper con un COPJMP1 alineado al inicio de linea. A partir de
	/// aqui el engine no vuelve a usar exec: el bucle es espera activa por
	/// VPOSR. Es close-to-the-metal: el sistema operativo no arbitra esta lista.
	void takeover_display(eng::ChipView<eng::CopperTag> copper_words);

	/// **Toma de control del SISTEMA** (procedimiento canónico completo, idempotente):
	/// `Forbid()` + `graphics.library` (`LoadView(NULL)`, 2×`WaitTOF`, `OwnBlitter`) +
	/// guarda de `INTENA`/`DMACON`/`ADKCON` para la restauración. Llamar en `init` antes de
	/// `takeover_display`. Ver
	/// `docs/reference/amiga/hardware/takeover-y-restauracion-canonica.md`.
	[[nodiscard]] bool takeover_system();

	/// **Devuelve el control al SO** (inverso de `takeover_system`): apaga DMA/IRQ, restaura
	/// el vector de nivel 3 y el copper del sistema (`copinit`), los registros guardados,
	/// `DisownBlitter`/`LoadView`/2×`WaitTOF` y `Permit()`. Tras esto la demo ya no debe
	/// tocar el chipset.
	void restore_system();

	/// `true` si el **slot de IRQ de blit** (nivel 3, bit BLIT) ya está ocupado por un
	/// servicio (bombeo de fondo del `Engine`, feeder async, cola de blits…). El slot es
	/// **exclusivo**: quien lo necesite debe comprobarlo antes (o usar
	/// `Engine::set_blit_service_enabled(false)` si va a poseerlo). Ver
	/// `docs/engine/architecture/COHERENCIA_DE_SETUP.md`.
	[[nodiscard]] bool has_blit_service() const noexcept;

	/// Instalaciones de servicio de blit **rechazadas** por slot ocupado (global de
	/// diagnóstico: si una demo esperaba su feeder async y esto sube, ese es el motivo).
	[[nodiscard]] static eng::u32 blit_service_conflicts() noexcept;

	/// Cambia la copperlist activa por otra ya construida en Chip RAM (swap).
	///
	/// NO toma el control del display ni dispara COPJMP1: solo actualiza
	/// COP1LC. El Copper recarga el puntero solo al comienzo del proximo
	/// VBlank, asi que es seguro llamarla en cualquier punto del frame (doble
	/// buffer: la 201 la llama cada frame). Requiere que `takeover_display`
	/// se haya llamado al menos una vez; en caso contrario se comporta como
	/// una toma de control de un solo intento (compatibilidad con drivers
	/// antiguos que solo conocian `install_copper_list`).
	void install_copper_list(eng::ChipView<eng::CopperTag> copper_words);

	/// Detiene los canales DMA del display antes de liberar la escena/copperlist que consumen.
	/// No devuelve el control al sistema operativo: `takeover_display` ya congeló sus IRQ.
	void stop_display();

	/// Ejecuta los trabajos hardware descritos por un `FramePlan`.
	///
	/// Por ahora solo materializa BOBs enmascarados mediante Blitter. Los parches de
	/// paleta pertenecen a la escena (offsets internos de su copperlist).
	///
	/// **Contrato de sincronía**: espera al **último blit** del plan (`wait_blitter`)
	/// antes de devolver; cualquier lectura del bitmap posterior al retorno observa las
	/// escrituras del plan (para verificar píxeles usa `eng::playfield::read_visible_pixel`
	/// y, contra lecturas transitorias, `read_confirm`). Anomalía abierta: al mezclar
	/// jobs `CopyRect` y una racha cookie-cut en el MISMO plan puede perderse un plano de
	/// forma intermitente (DT-022, `docs/debugging/investigaciones/121-actor-plano-0-y-carencias-blits.md`);
	/// hasta su repro/fix, separa esas rutas en planes distintos o verifica con lectura.
	/// **Consulta no bloqueante** de la ventana de raster para los BOBs del plan.
	/// El programa decide: `Now` = se puede escribir ya; `Wait` = el haz está
	/// dentro de la caja, `retry_line` es la línea segura; `Defer` = no cabe
	/// antes del deadline. No espera ni ejecuta nada.
	enum class BeamWriteDecision : u8 { Now, Wait, Defer };
	struct BobBeamWindow {
		u16 line = 0u;       ///< línea actual de `VPOSR`
		u16 retry_line = 0u; ///< línea segura a partir de la cual reintentar
		BeamWriteDecision decision = BeamWriteDecision::Now;
	};
	[[nodiscard]] BobBeamWindow bob_beam_window(const graphics::FramePlan& plan) const;

	[[nodiscard]] bool execute_frame_plan(const graphics::FramePlan& plan);

	/// Resultado de una ejecución beam-aware por grupos de BOBs.
	struct FramePlanExecution {
		enum class Status : u8 { Nothing, All, BobsDeferred };
		Status status = Status::Nothing;
		u16 executed = 0u;
		u16 deferred_bobs = 0u;
		u16 first_deferred = 0xffffu;
		u16 retry_line = 0u;
		u32 deferred_groups = 0u; ///< bit `g` = el grupo `g` se difirió entero
		u16 max_lateness = 0u; ///< peor latencia de un grupo diferido (lineas)
		u16 max_group_lines = 0u; ///< duracion medida del grupo BOB mas largo
		u16 last_group_lines = 0u; ///< duracion medida del ultimo grupo
	};
	[[nodiscard]] const FramePlanExecution& last_frame_plan_execution() const noexcept {
		return m_last_plan_execution;
	}
	/// Espera activa al haz (solo setup/depuración). El camino normal difiere los
	/// grupos no seguros y conserva el arte anterior completo.
	void set_bob_beam_wait(bool enabled) noexcept { m_bob_beam_wait = enabled; }
	[[nodiscard]] bool bob_beam_wait() const noexcept { return m_bob_beam_wait; }

	/// **Ejecuta el `FramePlan` de forma asíncrona** (vía IRQ de blit, `BLITTER_INTENT_QUEUE.md`
	/// §6 vía I): lanza el primer trabajo (`wait=false`) y **vuelve de inmediato**; la IRQ de fin
	/// de blit (nivel 3, bit BLIT) programa el siguiente trabajo, y así hasta agotar el plan. La
	/// CPU queda libre durante la cadena (medido: ~98 % menos ciclos que el poll en la 212).
	///
	/// El `plan` debe **sobrevivir** hasta que la cadena termine (`frame_plan_async_busy()`
	/// devuelva false); normalmente es el `FramePlan` de la escena, que no se limpia hasta el
	/// `present()` siguiente. Devuelve `false` si el plan está vacío o no se pudo instalar el
	/// servicio de IRQ (en ese caso, usar `execute_frame_plan`).
	[[nodiscard]] bool execute_frame_plan_async(const graphics::FramePlan& plan);

	/// `true` mientras la cadena asíncrona (o un blit suelto) sigue viva. Un juego que reutilice
	/// o libere el `FramePlan` debe esperar a que baje (p. ej. al final del frame).
	[[nodiscard]] bool frame_plan_async_busy() const noexcept;

	/// Espera a que la cadena asíncrona termine (bloqueo explícito, como `glFinish`).
	/// El giro **cede el bus al Blitter** (`wait_blitter`, BLTPRI nasty): un sondeo a
	/// pelo de `m_async_busy` desde la tarea principal expolia slots de bus al Blitter
	/// de la cadena y la alarga ~×2 (medido en la 116, DT-026: 5,7 campos/frame con
	/// sondeo pelado vs ~2,6 con nasty).
	void frame_plan_async_wait() noexcept {
		while (frame_plan_async_busy()) {
			(void)wait_blitter();
		}
	}

	/// **Diagnóstico de la cadena async** (contadores globales, leíbles por la demo/HUD):
	/// lanzamientos del primer job, IRQs de fin de blit atendidas, cierres de cadena y
	/// submits con éxito dentro de la ISR. Definidos en `amiga_blitter.cpp`.
	[[nodiscard]] static eng::u32 blit_async_launches() noexcept;
	[[nodiscard]] static eng::u32 blit_async_irqs() noexcept;
	[[nodiscard]] static eng::u32 blit_async_ends() noexcept;
	[[nodiscard]] static eng::u32 blit_async_submits() noexcept;
	/// Rachas de estado fijo (`BlobBatch`) arrancadas dentro de la cadena async: cada una cubre
	/// varios objetos con los registros comunes programados una sola vez.
	[[nodiscard]] static eng::u32 blit_async_runs() noexcept;

	/// **Avisos de la cadena** (`FramePlan::add_notify`): `fn(ctx, ticket)` se ejecuta **en la ISR**
	/// de fin de blit al cruzar cada marca. Debe ser corto y **IRQ-safe** (típico: `port.post`).
	/// Sin callback instalado, los avisos se consumen igual (no se disparan efectos).
	using ChainNotifyFn = void (*)(void* ctx, eng::u32 ticket);
	void set_blit_chain_notify(ChainNotifyFn fn, void* ctx) noexcept {
		m_chain_notify = fn;
		m_chain_notify_ctx = ctx;
	}

	/// **Capacidades de rasterizado** del backend: OCS/AGA tienen Blitter (bus de 16 bits;
	/// AGA admite FMODE 32/64) con fill/line/shift/minterms. Un backend host declararía
	/// `blitter = false`. Ver `playfield::RasterCaps`.
	[[nodiscard]] constexpr eng::playfield::RasterCaps raster_caps() const {
#if defined(K_AGA)
		// Target AGA (A1200/A4000/CD32): bus de 64 bits con FMODE=4x.
		return eng::playfield::RasterCaps { true, 64u, true, true, true, true, 60u };
#else
		// Target OCS (A500): bus de 16 bits.
		return eng::playfield::RasterCaps { true, 16u, true, true, true, true, 60u };
#endif
	}

	/// Instala en la escena el **rasterizador** coherente con `raster_caps()` (Blitter si
	/// lo hay, CPU si no) y una `RasterPolicy` por defecto (`Auto` + umbral). La escena no
	/// conoce al backend: este solo le pasa la elección.
	template <class Scene>
	void install_raster(Scene& scene) const {
		const eng::playfield::RasterCaps caps = raster_caps();
		const eng::playfield::AccelMode mode =
			caps.blitter ? eng::playfield::AccelMode::Auto : eng::playfield::AccelMode::Cpu;
		const eng::u16 min_px = caps.blitter ? static_cast<eng::u16>(64u) : static_cast<eng::u16>(0u);
		scene.set_raster(caps.blitter ? &eng::playfield::kBlitterRaster : &eng::playfield::kCpuRaster,
				 eng::playfield::RasterPolicy {mode, min_px, true});
	}

	/// Bloque de registros custom (`$DFF000`) **tipado**. Para rutinas de lote `inline`
	/// (p. ej. `eng::amiga::OrBlobBatch`) que programan hardware sin un `jsr` por objeto.
	[[nodiscard]] eng::amiga::HwRegs hw_regs() const noexcept {
		return eng::amiga::HwRegs::instance();
	}

	/// Rellena triangulos planos con el **Blitter**: por cada triangulo dibuja el
	/// contorno (line mode XOR, ONEDOT) + area fill inclusivo en un plano-mascara
	/// de 1 bit y luego hace cookie-cut de la mascara a cada bitplane segun el
	/// color. `mask` es un plano 1 bit en Chip RAM con el mismo `row_bytes` y
	/// tamano que el destino. Es la ruta rapida de hardware; el llamador conserva
	/// las rutinas CPU por tramos de byte como alternativa (p. ej. `fill_span`).
	bool fill_triangles_blitter(const FlatTriangle* tris, u32 count,
				    eng::PlaneBytes dst, u8 planes, u16 row_bytes, u32 plane_bytes,
				    eng::MaskBuffer mask);

	/// Ruta robusta de relleno con Blitter: el llamador construye con la CPU una
	/// **máscara** de 1 bit (por tramos, `fill_span`) y el Blitter hace el
	/// **cookie-cut** de la máscara a cada bitplane de color (`D=A|D` si el bit del
	/// color esta a 1, `D=~A&D` si a 0). Combina lo mejor de ambos: la CPU escribe 1
	/// plano y el Blitter (en paralelo) materializa los planos de color. La region
	/// se ajusta a palabra automaticamente.
	bool blit_fill_from_mask(eng::MaskBytes mask, eng::PlaneBytes dst, u8 planes, u16 row_bytes,
				 u32 plane_bytes, s16 x, s16 y, u16 w, u16 h, u8 color);

	/// Dibuja una linea por hardware con el Blitter, en la secuencia EXACTA de
	/// `DrawObject` de la demo `wireframe` del demoscene (line mode OR, sin ONEDOT):
	/// `bltcon0 = rorw(x0&15,4)|BC0F_LINE_OR`, `bltcon1 = LINEMODE|SUD/AUL/SUL|
	/// SIGNFLAG|rorw(x0&15,4)`, `bltamod = derr-dmax`, `bltbmod = dmin*2`,
	/// `bltapt = (void*)derr`, `bltsize = (dmax<<6)+66`. `row_bytes` = bytes por
	/// fila del plano (el original usa WIDTH/8). Linea OR sobre el destino.
	bool blitter_line(eng::PlaneBytes plane, u16 row_bytes, s16 x0, s16 y0, s16 x1, s16 y1);

	/// **Colisión pixel-perfect por Blitter**: hace `scratch = a & b` (minterm `$C0`) por
	/// plano y devuelve `true` si alguna palabra del rect es distinta de 0. `words`×`rows`
	/// es el rect (en palabras de 16 px × filas). Referencia CPU: `playfield::collide_cpu`.
	/// **Verificada en hardware**: self-test de la demo 077 (colisión y no-colisión).
	bool blitter_collide(eng::PlaneBytes a, eng::PlaneBytes b, eng::PlaneBytes scratch,
			     u8 planes, u16 row_bytes, u32 plane_bytes, u16 words, u16 rows);

	/// **Colisión de hardware de sprites**: configura `CLXCON` (`$DFF098`) según
	/// `graphics::sprite_collision.hpp` (qué pares de sprite y bitplanes participan).
	void set_sprite_collision(graphics::SpriteCollisionConfig cfg);

	/// Lee y decodifica `CLXDAT` (`$DFF00E`). **Se autolimpia al leer**: llamar una vez por
	/// frame. Devuelve qué colisiones se registraron desde la última lectura.
	[[nodiscard]] graphics::SpriteCollisionResult read_sprite_collision();

	/// **Copia lineal por Blitter** (`memcpy` de RAM arbitraria): `D = A` (minterm `$F0`),
	/// módulos 0, palabras contiguas (Chip/Fast). `wait = true` espera al Blitter (síncrona);
	/// `wait = false` es **asíncrona**: lanza la copia y vuelve, y el llamador sincroniza con
	/// `blitter_busy()` (polling) o el **servicio de fondo** (`set_blitter_service`, que se
	/// drena durante la espera). **Cuándo conviene** frente a una copia CPU: cuando hay
	/// trabajo de CPU que **solapar** con la copia (el bus es el mismo, pero la CPU queda
	/// libre) o para copias grandes sin solape de CPU que quepan en un solo blit. Ver
	/// `docs/reference/amiga/techniques/blitter-memcpy.md`.
	///
	/// **OJO — el Blitter es único**: si algo más puede lanzar blits (p. ej. el Copper),
	/// hay que **serializar** y **no** usar `wait = false`. Ver la sección «Concurrencia»
	/// de `blitter-memcpy.md` y `docs/guides/roadmap/ROADMAP_BLITTER_COPPER.md`.
	bool blitter_memcpy(eng::Span<u8> dst, eng::Span<const u8> src, bool wait = true);

	/// **Ejecuta UN trabajo de Blitter** (`graphics::BlitJob`): es el mismo camino que
	/// `execute_frame_plan` (que encadena varios jobs), pero para un blit suelto sin montar
	/// un `FramePlan`. El descriptor cubre copias rectangulares (`CopyRect`, con
	/// `words_per_row`/`height`/`source_modulo_bytes`/`destination_modulo_bytes`: copias
	/// **lineales o strided**), BOBs cookie-cut, OR/lógicas, líneas, C2P, etc. Así el borde de
	/// scroll (`D = A`, `dst_mod = src_mod = 2`) y el parcheo de la copperlist
	/// (`words_per_row = 1`, `destination_modulo_bytes = 2`) no necesitan firmas propias ni
	/// punteros crudos: se describen con `BlitJob`.
	bool blitter_submit(const graphics::BlitJob& job, bool wait = true);

	/// **Relleno de polígonos compuesto por bitplane** (Blitter): para cada plano `p`,
	/// limpia el plano, dibuja el contorno XOR (ONEDOT) de las caras cuyo color tiene el
	/// bit `p` a 1 y hace **un area fill** (`FILL_XOR`); un fill por plano en vez de uno
	/// por polígono. `dest` es el bitmap contiguo (se escribe en su sitio). `pattern`
	/// opcional (plano 1-bit en Chip, `row_bytes` × `height`, patrón de
	/// `graphics::fill_pattern_plane_cpu`): tras el fill de cada plano se aplica con un
	/// blit `D = A & B` (`B = D`), convirtiendo el relleno sólido en tablero/punteado/
	/// líneas sin tocar el contorno. `pattern_period` (>0, filas uniformes del catálogo)
	/// abarata la aplicación por fases de fila (clear 2 c/palabra en las fases vacías y
	/// 4 c/palabra en el resto, en vez de 6). Referencia CPU:
	/// `graphics::fill_polygons_by_plane_cpu` (mismo parámetro `pattern`). Verificada por
	/// el self-test de 077.
	bool fill_polygons_by_plane(const graphics::PlanePolygon* faces, u32 n_faces,
				    eng::PlaneBytes dest, u16 row_bytes, u32 plane_bytes,
				    u8 planes, u16 width, u16 height,
				    eng::MaskBytes pattern = {}, u8 pattern_period = 0u);

	/// **Relleno por plano con patrón POR PLANO** (`patterns[p]`; entrada vacía = sólido):
	/// es la forma que pide la **mezcla de dos índices con damero de 1 píxel** — el damero y
	/// su inverso repartidos por plano según los bits de los dos colores
	/// (`graphics::fill_dither_plane_cpu`). Con `pattern_period > 0` cada plano de patrón
	/// solo necesita `row_bytes · period` bytes (2 filas para el damero); con 0, la caja
	/// completa (`row_bytes · height`). `patterns` debe tener al menos `planes` entradas.
	bool fill_polygons_by_plane_patterns(const graphics::PlanePolygon* faces, u32 n_faces,
					     eng::PlaneBytes dest, u16 row_bytes, u32 plane_bytes,
					     u8 planes, u16 width, u16 height,
					     eng::Span<const eng::MaskBytes> patterns,
					     u8 pattern_period,
					     u16 clear_x0 = 0u, u16 clear_y0 = 0u,
					     u16 clear_x1 = 0xffffu, u16 clear_y1 = 0xffffu);

	/// **Aplica un patrón 1-bit a un plano ya relleno** (`D = A & B`, `B = D`) sobre
	/// `[0, width) × [0, height)`: deja el contenido del plano donde el patrón tiene 1 y
	/// lo borra donde tiene 0. Es el paso que convierte un relleno sólido en damero /
	/// punteado / líneas, reutilizable sobre cualquier plano (p. ej. el contorno + area
	/// fill XOR de `retro::flat_shade_xor`). `pattern` es Chip, `row_bytes × period`
	/// (patrón de filas uniformes, `pattern_period > 0`) o `row_bytes × height`
	/// (`pattern_period == 0`). Asíncrono: el llamador sincroniza con `wait_blitter()`.
	bool blitter_apply_pattern(eng::PlaneBytes plane, u16 row_bytes, u16 width, u16 height,
				   eng::MaskBytes pattern, u8 pattern_period);

	/// Igual que ill_polygons_by_plane, pero limpia por plano SOLO el rectangulo
	/// [x0..x1]×[y0..y1] (union del bbox anterior y el actual): el barrido a pantalla
	/// completa cuesta ~9k ciclos/plano y el objeto suele moverse poco. El rectangulo debe
	/// cubrir todo pixel con contenido previo; el llamador lo garantiza (dirty tracking).
	bool fill_polygons_by_plane_dirty(const graphics::PlanePolygon* faces, u32 n_faces,
					  eng::PlaneBytes dest, u16 row_bytes, u32 plane_bytes,
					  u8 planes, u16 width, u16 height, u16 x0, u16 y0,
					  u16 x1, u16 y1);

	/// **Relleno por plano con spans CPU + cookie-cut** (sin contorno XOR ni área fill): por cada plano limpia una vez y estampa las caras cuyo bit `p` de color esté a 1 con máscara 1 bit y `D = (A & B) | D`. Es el camino validado por cara (087/089) aplicado por plano: inmune a paridad, winding y solapes (unión OR). `mask` debe ser Chip con al menos `row_bytes · height` bytes.
	bool fill_polygons_by_plane_spans(const graphics::PlanePolygon* faces, u32 n_faces,
					  eng::PlaneBytes dest, u16 row_bytes, u32 plane_bytes,
					  u8 planes, u16 width, u16 height, eng::MaskBuffer mask);

	/// Línea por Blitter en modo `ONEDOT` con minterm **EOR** (`BC0F_LINE_EOR`),
	/// secuencia EXACTA de `DrawObject` de `flatshade-convex`: se usa para el
	/// contorno de polígonos (un píxel por fila) que luego rellena
	/// `blitter_area_fill`. Sin `SIGNFLAG` (como el original). Variante autónoma:
	/// fija los comunes (`blitter_lines_begin`), dibuja y espera al final.
	/// `d_base` replica el truco del original (`bltdpt = planes`, la base del
	/// bitmap, NO la dirección calculada): si es `nullptr` se usa la dirección de
	/// la línea.
	bool blitter_line_eor(eng::PlaneBytes plane, u16 row_bytes, s16 x0, s16 y0, s16 x1, s16 y1,
			      eng::u8* d_base = nullptr);

	/// Inicia los registros comunes del **modo línea** (copia o EOR): `BLTAFWM/ALWM`,
	/// `BLTADAT`, `BLTBDAT`, `BLTCMOD`, `BLTDMOD` con los mismos valores que produce el
	/// encoder para ambos minterms, una sola vez por grupo de líneas, como el preludio de
	/// `DrawObject` (flatshade-convex y wireframe). NO espera al Blitter: el llamador
	/// sincroniza antes de la primera `blitter_line_*_draw`.
	///
	/// **`BLTDPT` no va aquí**: el modo línea lo muta durante el blit (el primer píxel
	/// de cada línea va por D) y cada `blitter_line_draw` debe reescribirlo al punto
	/// inofensivo (base del bitmap / la propia línea). Hoistarlo rompió la paridad del
	/// contorno — rayas horizontales (regresión 2026-10-17).
	void blitter_lines_begin(u16 row_bytes);

	/// Parámetros de línea (ONEDOT o copia) precalculados: son independientes del plano
	/// (solo cambia el puntero C entre planos de la misma arista). Permiten calcular
	/// el Bresenham UNA vez por arista y reutilizarlo en los N planos del color,
	/// como hace el `DrawObject` del original (que avanza `bltcpt += plane_bytes`).
	/// `row_offset` es el desplazamiento de la línea dentro del plano.
	/// Alias del tipo de dominio `eng::graphics::LineEor` (las demos usan el nombre de
	/// dominio; el backend rellena sus campos).
	using LineEorParams = eng::graphics::LineEor;

	/// Calcula los parámetros de una línea en **modo copia** (minterm `LINE_OR`, sin
	/// `ONEDOT`) sin programar el Blitter, para el trazado de alambre
	/// (`eng::retro::wire_lines`). A diferencia de la EOR, las aristas **horizontales**
	/// son válidas (el original de wireframe las dibuja).
	bool blitter_line_prepare(LineEorParams& out, u16 row_bytes, s16 x0, s16 y0, s16 x1, s16 y1);

	/// Calcula los parámetros de una línea EOR sin programar el Blitter. Devuelve
	/// `false` para aristas horizontales (`y0 == y1`), que no aportan contorno.
	bool blitter_line_eor_prepare(LineEorParams& out, u16 row_bytes, s16 x0, s16 y0, s16 x1, s16 y1);

	/// Programa UNA línea con parámetros ya preparados (`blitter_line_prepare` o
	/// `blitter_line_eor_prepare`), asumiendo los comunes fijados por
	/// `blitter_lines_begin`. `plane_ptr` es el inicio del plano; `d_base` permite el
	/// truco del original de flatshade (`bltdpt = base del bitmap`) y `nullptr` deja el
	/// destino en la propia línea (modo copia y wireframe).
	void blitter_line_draw(const LineEorParams& p, eng::u8* plane_ptr, eng::u8* d_base,
			       bool wait = true);

	/// Relleno por **area fill XOR** (paint-bucket del Blitter), port de
	/// `BitmapFillFast` de `flatshade-convex`: parte de la última palabra del bitmap
	/// (`planes` planos contiguos de `plane_bytes`) y rellena el hueco dejado por el
	/// contorno (`blitter_line_eor`). `width` en píxeles (múltiplo de 16).
	/// `wait=false` lanza el fill sin esperarlo (para solaparlo con trabajo de CPU o
	/// con la espera de VBlank); el llamador debe sincronizar con `wait_blitter()`
	/// antes de reprogramar registros o mostrar el buffer.
	///
	/// `bbox` (opcional, `{minX, maxX, minY, maxY}` en filas del plano) **acorta el
	/// barrido** sin tocar la semilla por defecto: la semilla se pone en la fila
	/// `min(maxY+2, height-1)` del ÚLTIMO plano y el barrido termina tras procesar la
	/// fila `max(minY-2, 0)` del PLANO 0 — las filas externas son limpias por
	/// contrato (el `bbox` es de TODO el contorno escrito, con margen) y el fill XOR
	/// las deja intactas (una fila sin cruces reescribe D con su propio valor), así
	/// que omitirlas es un NO-OP de píxel. Un solo blit contiguous (los `planes` son
	/// contiguos): NO vale trocear por plano (se serializa). Si los márgenes no
	/// aplican (objeto a sangre) cae al barrido completo.
	bool blitter_area_fill(eng::PlaneBytes dst, u8 planes, u16 row_bytes, u32 plane_bytes, u16 width, u16 height,
			       bool wait = true, const eng::s16* bbox = nullptr);

	/// Rellena un **poligono convexo** (puntos de pantalla `xs`/`ys`, `n` vertices) con
	/// `color` en `planes` planos: limpia la mascara de su bbox, la rellena con **spans
	/// CPU** (el mismo generador convexo que la referencia) y expande el color con
	/// **cookie-cut** por plano (Blitter). Sin estado de paridad: las filas con un solo
	/// cruce (aristas horizontales y vertices extremos) no pueden rayar, a diferencia del
	/// antiguo contorno ONEDOT + area fill inclusivo.
	bool blitter_fill_polygon(eng::PlaneBytes dst, u8 planes, u16 row_bytes, u32 plane_bytes,
				  const s16* xs, const s16* ys, u8 n, u8 color, eng::MaskBuffer mask);

	/// Igual que `blitter_fill_polygon` (spans CPU + cookie-cut) pero con la geometria del destino EXPLICITA,
	/// para servir tanto a planos CONTIGUOS (base + `plane_stride` entre planos,
	/// `row_stride` = `row_bytes`) como INTERLEAVED (una fila de cada plano seguida:
	/// `plane_stride` = `row_bytes`, `row_stride` = `planes*row_bytes`). `plane_base`
	/// es el inicio del plano 0 (fila 0) del bitmap; `mask` es un plano 1 bit con
	/// stride `row_bytes`. `bitmap_w`/`bitmap_h` acotan el recorte al bitmap real
	/// (el playfield puede ser mas bajo que 256). Es la ruta que usa el engine para
	/// el relleno por Blitter de un `CanvasPlayfield` interleaved (capa FG en DPF).
	bool blitter_fill_polygon_strided(eng::u8* plane_base, u8 planes, u32 plane_stride,
					  u32 row_stride, u16 row_bytes, u16 bitmap_w, u16 bitmap_h,
					  const s16* xs, const s16* ys, u8 n, u8 color, eng::MaskBuffer mask);

	/// Borra (D=0) una region de `w`x`h` en `planes` planos contiguos con separacion
	/// `plane_bytes`, alineando a palabra. Equivale a `BlitterClear` del demoscene.
	bool blitter_clear(eng::PlaneBytes dst, u8 planes, u16 row_bytes, u32 plane_bytes, u16 w, u16 h,
			   bool wait = true);

	/// Limpia (D=0) el rectangulo `words` x `rows` que empieza en `(wx0, y0)` de UN
	/// plano (util para acotar el borrado a la bounding-box del objeto). `wx0`
	/// alineado a palabra.
	bool blitter_clear_rect(eng::PlaneBytes plane, u16 row_bytes, u16 wx0, s16 y0, u16 words, u16 rows,
				bool wait = true);

	/// Una entrada del lote de BOBs OR intercalados (port de `DrawObject` de bobs3d).
	/// Alias del tipo de dominio `eng::graphics::OrBob`.
	using OrBobEntry = eng::graphics::OrBob;

	/// Dibuja un **lote de BOBs OR intercalados** fijando los campos CONSTANTES del
	/// blit UNA sola vez (`BLTCON1`, `BLTAFWM/ALWM`, `BLTAMOD`, `BLTBMOD`, `BLTDMOD`,
	/// `BLTSIZE`); por objeto solo escribe `BLTCON0` (minterm `A_OR_B` + ASH),
	/// `BLTAPT`, `BLT(B/D)PT` y espera. Es el bucle exacto de `DrawObject` de
	/// `demoscene-repo-orig/effects/bobs3d/bobs3d.c` (`A_OR_B`, `B = D = destino`,
	/// atlas **denso** sin guarda y 3 palabras por fila).
	///
	/// `words` = palabras por fila (`BOBW/16`), `height` = filas totales
	/// (`BOB alto * planos`), `source_modulo` = `BLTAMOD` (0 con atlas denso),
	/// `dest_modulo` = `BLTBMOD`=`BLTDMOD` (`bytes_por_fila_plano - words*2`).
	/// Las entradas se procesan en orden; el Blitter se espera antes de programar
	/// cada una (como el original). Es la ruta de coste cero para muchos BOBs.
	bool blitter_or_bobs(const OrBobEntry* entries, u32 count, u16 words, u16 height,
			     s16 source_modulo, s16 dest_modulo);

	/// Variante **en streaming** del lote de BOBs, sin array intermedio: el llamador
	/// recorre sus datos y por cada objeto calcula su entrada y la lanza. Es la
	/// estructura exacta de `DrawObject` (el calculo del vertice y la programacion del
	/// blit en el mismo bucle), y evita escribir/leer la lista de entradas.
	///
	///   blitter_or_bobs_begin(words, height, amod, dmod);
	///   for (cada objeto) blitter_or_bobs_one(src, dst, shift);
	///   blitter_or_bobs_end();
	void blitter_or_bobs_begin(u16 words, u16 height, s16 source_modulo, s16 dest_modulo);
	/// Lanza UN BOB (espera al anterior, escribe `BLTCON0` OR + `APT/BPT/DPT` + start).
	/// `source`/`dest` son `graphics::BlitPtr` (Chip RAM).
	void blitter_or_bobs_one(eng::graphics::BlitPtr source, eng::graphics::BlitPtr dest, u8 shift);
	/// Espera al ultimo BOB. `false` si el Blitter no responde.
	bool blitter_or_bobs_end();

	/// **Racha de blits** genérica en streaming (coste cero, sin `FramePlan`): fija el estado
	/// común con `blitter_blob_run_begin(op, ...)`, por objeto llama `blitter_blob_run_one`
	/// (espera al anterior, escribe solo los registros que cambian) y cierra con
	/// `blitter_blob_run_end`. Es el bucle del `main.c` de referencia envuelto como API: el
	/// llamador describe objetos y el backend emite registro a registro, **sin plan intermedio
	/// ni copia**. `op` = `eng::amiga::BlobOp::{Or,CookieCut,Opaque,Clear}`.
	void blitter_blob_run_begin(eng::amiga::BlobOp op, u16 words, u16 height, s16 amod, s16 bmod,
				    s16 cmod, s16 dmod);
	/// `a`/`b`/`d` son `graphics::BlitPtr` (dirección DMA en Chip RAM): un `void*` suelto no
	/// compila (ver `INTERNAL_TYPE_SYSTEM.md` §3.5).
	void blitter_blob_run_one(eng::graphics::BlitPtr a, eng::graphics::BlitPtr b,
				  eng::graphics::BlitPtr d, u8 shift);
	/// Fija las ventanas de máscara (`BLTAFWM`/`BLTALWM`) de la racha en curso. Uso típico:
	/// `blitter_blob_run_masks(0xffff, 0x0000)` para los BOBs de 3 palabras con desplazamiento
	/// (descarta la tercera palabra; ver `BlobBatch::set_window_masks`).
	void blitter_blob_run_masks(u16 afwm, u16 alwm) { m_blob_run.set_window_masks(afwm, alwm); }
	bool blitter_blob_run_end();

	/// **Cola de blits encadenados por IRQ** (INTF_BLIT → nivel 3; sin esperas activas por job).
	/// El hardware no tiene cola (`BLTSIZE` con el Blitter ocupado espera), así que el patrón
	/// sin esperas es encolar el estado completo de cada job y dejar que la IRQ de fin de blit
	/// arranque el siguiente. `enable_blitter_queue` toma el slot de la IRQ de blit (exclusivo);
	/// el flujo es `begin` (estado común) → N × `one` (encola) → `drain` (solo donde haga falta
	/// el resultado). Los punteros deben quedar válidos hasta que la cola se drene. Ver
	/// `VALIDATION.md` §4 de la 218 y la ficha de la técnica (presupuesto por job).
	void enable_blitter_queue();
	void blitter_queue_begin(eng::amiga::BlobOp op, u16 words, u16 height, s16 amod, s16 bmod,
				 s16 cmod, s16 dmod);
	void blitter_queue_masks(u16 afwm, u16 alwm);
	void blitter_queue_one(eng::graphics::BlitPtr a, eng::graphics::BlitPtr b,
			       eng::graphics::BlitPtr d, u8 shift);
	/// Arranca la cadena tras encolar (los jobs se escriben con el Blitter parado; el arranque
	/// solapa la ejecución con el trabajo de CPU que venga después). Sin él, la cola no corre.
	void blitter_queue_kick();
	void blitter_queue_drain();

	/// **Tira de scroll** (columna entrante pre-compuesta): copia `planelines` planelíneas de `src`
	/// (contiguo, `BLTAMOD=0`) al anillo interleaved `dst` (salto `dmod` bytes/planelínea) con
	/// `words` palabras/planelínea y fine shift `shift` (0..15). Parte en trozos de `<= 1024`
	/// planelíneas (límite de 10 bits del campo H de `BLTSIZE`). Es la ejecución del descriptor de
	/// `field/strip_scroller.hpp` (`strip_blit_desc`). Ver `SCROLL_VARIANTS.md`.
	/// `src`/`dst` son direcciones DMA en Chip (`graphics::BlitPtr`): un puntero suelto no compila
	/// (ver `INTERNAL_TYPE_SYSTEM.md` §3.5).
	bool blitter_strip_column(eng::graphics::BlitPtr src, eng::graphics::BlitPtr dst, u16 words,
				  s16 dmod, u16 planelines, u8 shift);

	/// Area fill `XOR` del mismo rectangulo de UN plano (semilla = ultima palabra
	/// del rectangulo, recorrido descendente). Port de `BitmapFillFast` acotado a
	/// una caja, para no barrer el bitmap completo cada frame.
	bool blitter_area_fill_rect(eng::PlaneBytes plane, u16 row_bytes, u16 wx0, s16 y0, u16 words, u16 rows,
				    bool wait = true);

	/// **Rellena un rectangulo axis-aligned con el Blitter** (D-only, minterm `$FF`/`$00` por
	/// plano: 1 si el bit del color esta a 1, 0 si no). Geometria en strides explicitos (sirve
	/// para planos contiguos e interleaved): `plane_stride` = bytes entre planos, `row_stride` =
	/// bytes entre filas del mismo plano, `row_bytes` = bytes por fila. Enmascara la primera y
	/// ultima palabra para rectangulos no alineados a palabra. Sincrono (`wait`). Es el motor de
	/// `playfield::RectFillSink` (relleno de cajas de UI por hardware).
	bool blitter_fill_rect(eng::u8* plane_base, u8 planes, u32 plane_stride, u32 row_stride,
			       u16 row_bytes, u16 bitmap_w, u16 bitmap_h, s32 x, s32 y, u16 w, u16 h,
			       u8 color, bool wait = true);

	/// **Fill strided de palabras** con el Blitter (D=A, A deshabilitado -> `BLTADAT` constante; 1 palabra por fila): escribe `value` en `rows` palabras separadas `stride_words` (palabras). Pensado para parchear la **copperlist** (p. ej. `SPRxPOS`, que es constante por columna) sin tocar la CPU. `d` = dirección DMA en Chip (alineada a palabra); se construye desde una vista tipada con `graphics::blit_ptr`. Sincrono (`wait`).
	bool blitter_fill_words_strided(eng::graphics::BlitPtr d, eng::u16 value, eng::u16 rows,
					u16 stride_words, bool wait = true);

	/// **Copy strided de palabras** con el Blitter (A -> D, minterm `$F0`): `words` palabras por fila en `rows` filas, modulos en palabras. Pensado para volcar columnas del mundo a la copperlist (`DATB`+`DATA`) sin CPU. `s`/`d` = direcciones DMA en Chip (alineadas a palabra), construidas con `graphics::blit_ptr`. Sincrono (`wait`).
	bool blitter_copy_words_strided(eng::graphics::BlitPtr s, eng::graphics::BlitPtr d, eng::u16 words,
					eng::u16 rows, u16 smod_words, u16 dmod_words, bool wait = true);

	/// Escribe el registro de datos de un bitplane (`BLTxDAT`, $110 + 2*plane). Lo
	/// usa fire-rgb para los bits HAM fijos de los planos 4/5 (`0x7777`/`0xcccc`).
	void set_bitplane_dat(u8 plane, u16 value);

	/// Estado del C2P 4 bpp por Blitter (portado de `ChunkyToPlanar` de fire-rgb).
	/// Alias del tipo de dominio `eng::graphics::C2p4` (las demos usan el nombre de
	/// dominio; el backend programa las fases).
	using C2p4State = eng::graphics::C2p4;

	/// Ejecuta UNA fase del C2P 4 bpp (0..12, como el original) y espera al Blitter.
	/// Devuelve false si el Blitter no responde. La fase 12 (parcheo de BPLxPT) la
	/// gestiona el llamador (aqui solo se avanza).
	bool c2p_4bpp_step(C2p4State& state);

	/// Programa la fase actual del C2P 4 bpp **sin esperar** al Blitter y avanza el
	/// contador de fase. Es la mitad "arranca y sigue" de `c2p_4bpp_step`, pensada
	/// para solapar el C2P con el trabajo de CPU del frame siguiente (lo que el
	/// original hacia por **interrupcion de blit**). El llamador debe comprobar
	/// `blitter_busy()` antes de programar la fase siguiente.
	bool c2p_4bpp_program(C2p4State& state);

	/// `true` mientras el Blitter esta ocupado (bit BBUSY de DMACONR). Permite
	/// encadenar las fases del C2P por sondeo sin bloquear la CPU.
	bool blitter_busy() const;

	/// Espera a que el Blitter termine. Util para solapar un blit con trabajo de
	/// CPU: se lanza el blit con `wait=false` (clear/area fill), se hace CPU, y se
	/// sincroniza aqui antes de reprogramar registros o mostrar el buffer.
	bool wait_blitter();

	/// Inicia el subsistema de audio (SFX mixer + reproductores de música) y enlaza el
	/// `GameAudio` de la capa de juego a este `AudioSystem`. Debe llamarse después de
	/// `configure_memory` (necesita el bloque Chip para el buffer del mixer) y después de
	/// `takeover_display` (el mixer instala su interrupción de audio).
	bool audio_init() {
		if (m_composition_playing) return false;
		m_game_audio.attach(m_audio);
		if (!m_game_audio.init(m_memmanager)) return false;
		return true;
	}

	/// Como `audio_init()`, con perfil de audio explícito (modo/máscaras).
	bool audio_init(const eng::audio::AudioConfig& cfg) {
		if (m_composition_playing) return false;
		m_game_audio.attach(m_audio);
		if (!m_game_audio.init(m_memmanager, cfg)) return false;
		return true;
	}

	/// Acceso al subsistema de audio (SFX + música). Úsalo desde el juego para
	/// `play_sfx`/`play_music` sin instanciar un `AudioSystem` por demo.
	eng::audio::AudioSystem& audio() { return m_audio; }
	const eng::audio::AudioSystem& audio() const { return m_audio; }

	/// **Audio de juego** (`GameAudio`): banco por nombre + política de voces + ducking sobre
	/// el `AudioSystem`. Se enlaza por pereza al `AudioSystem` la primera vez que se pide para
	/// que `App::play_sfx`/`App::game_audio()` funcionen sin inicializar si el juego no usa audio.
	eng::audio::GameAudio& game_audio() {
		if (!m_game_audio.attached()) m_game_audio.attach(m_audio);
		return m_game_audio;
	}
	const eng::audio::GameAudio& game_audio() const { return m_game_audio; }

	/// **Registra un SFX de juego por nombre de asset** en el banco de `game_audio`: resuelve la
	/// muestra del manifiesto (`game_assets().sample(name)`) y guarda la política `SfxSpec`
	/// (prioridad, máximo de instancias, cooldown y ducking). El nombre es una vista no
	/// propietaria en el banco: debe sobrevivir (literal o tabla estática). Devuelve `false` si
	/// la muestra no existe o la muestra está vacía. Lo usa `App::define_sfx`.
	[[nodiscard]] bool define_sfx_asset(eng::util::StringView name,
					    const eng::audio::SfxSpec& spec) {
		const eng::AudioSample sample = m_game_assets.sample(name);
		if (sample.raw().empty()) return false;
		eng::audio::SfxDef def {};
		def.data = sample.raw();
		def.priority = spec.priority;
		def.max_instances = spec.max_instances;
		def.cooldown_frames = spec.cooldown_frames;
		def.duck_music = spec.duck_music;
		return game_audio().bank().add(name, def);
	}

	/// Inicia/reanuda Paula DMA para un buffer PCM8 Chip ya preparado. El playback ACP1 es exclusivo.
	void start_audio_buffer(u8 channel, const u8* sample, u16 words, u16 period, u8 volume) {
		if (!m_composition_playing || m_audio.sfx().ready()) return;
		m_paula.set_period(channel, period);
		m_paula.set_volume(channel, volume);
		m_paula.set_buffer(channel, sample, words);
		m_paula.start_channel(channel);
	}

	/// Publica una ventana de síntesis preparada en AUD1..AUD3; no acepta la ruta mixer ni buffers impares.
	[[nodiscard]] bool start_synth_window(const eng::audio::SynthPlaybackWindow& window, eng::Span<const u8> sample) {
		if (window.route != eng::audio::SynthRoute::PaulaRequired || window.hardware_channel < 1u || window.hardware_channel > 3u ||
			sample.empty() || (sample.size() & 1u) != 0u || sample.size() > 131070u || !m_composition_playing || m_audio.sfx().ready()) return false;
		start_audio_buffer(window.hardware_channel, sample.data(), static_cast<u16>(sample.size() / 2u), window.period, window.volume);
		return true;
	}

	/// Cambia el buffer PCM del canal en la IRQ de audio; no asigna ni decodifica.
	void swap_audio_buffer(u8 channel, const u8* sample, u16 words) {
		if (m_composition_playing) m_paula.set_buffer(channel, sample, words);
	}

	/// Cambia una ventana Paula ya preparada y actualiza periodo/volumen en el límite de evento.
	[[nodiscard]] bool swap_synth_window(const eng::audio::SynthPlaybackWindow& window, eng::Span<const u8> sample) {
		if (window.route != eng::audio::SynthRoute::PaulaRequired || window.hardware_channel < 1u || window.hardware_channel > 3u ||
			sample.empty() || (sample.size() & 1u) != 0u || sample.size() > 131070u || !m_composition_playing) return false;
		m_paula.set_period(window.hardware_channel, window.period); m_paula.set_volume(window.hardware_channel, window.volume);
		swap_audio_buffer(window.hardware_channel, sample.data(), static_cast<u16>(sample.size() / 2u));
		return true;
	}

	/// Detiene una voz de Paula sin cambiar la propiedad del vector nivel 4; apto para EOF en IRQ.
	void stop_audio_channel(u8 channel) { m_paula.stop_channel(channel); }

	/// Inicia la propiedad exclusiva ACP1 del nivel 4; falla si Photon ya está activo.
	bool composition_playback_begin() noexcept {
		if (m_audio.sfx().ready() || m_audio.music_playing() || m_composition_playing) return false;
		m_paula.silence();
		hw_regs().word(0x09cu / 2u) = 0x0780u;
		m_composition_playing = true;
		return true;
	}

	/// Libera la propiedad ACP1 del nivel 4 al detener la composición.
	void composition_playback_end() noexcept { m_composition_playing = false; }

	/// Indica si una composición digital ocupa la IRQ de Paula.
	[[nodiscard]] bool composition_playing() const noexcept { return m_composition_playing; }

	/// Silencia y detiene la voz ACP1 antes de liberar sus buffers DMA.
	void stop_composition_audio(u8 channel) {
		m_paula.set_volume(channel, 0u);
		m_paula.stop_channel(channel);
		m_composition_playing = false;
	}

	/// Instala el servicio exclusivo de Paula; falla si Photon ya posee el vector nivel 4.
	template <class C>
	[[nodiscard]] bool set_composition_audio_service(Service<C> task, C& user) {
		return set_audio_service(task, user);
	}

	/// Retira el servicio de Paula sin alterar el vector si lo posee otro subsistema.
	void clear_composition_audio_service() { clear_audio_service(); }

	/// Activa/desactiva warp mode del emulador mediante la ayuda de WinUAE-DBG.
	void set_warpmode(bool enabled);

	constexpr const Profile& profile() const { return m_profile; }
	constexpr const GameMemoryProfile& game_memory_profile() const noexcept { return m_game_memory; }
	constexpr MemorySystem& memory() { return m_memory; }
	constexpr const MemorySystem& memory() const { return m_memory; }
	constexpr const MemoryReport& memory_report() const { return m_memory_report; }
	/// **Bancos tipados** (Chip/Slow/Fast) para pedir memoria por uso; los buffers los entrega
	/// `configure_memory`. Ver `INTERNAL_TYPE_SYSTEM.md` §3.6.
	constexpr MemoryManager& memory_manager() { return m_memmanager; }
	constexpr const MemoryManager& memory_manager() const { return m_memmanager; }
	/// **Runtime de assets** (caché + E/S asíncrona): `backend.assets().load(path, size, policy)`.
	constexpr res::AssetRuntime<AssetCacheBackend, 8u>& assets() { return m_assets; }
	constexpr const res::AssetRuntime<AssetCacheBackend, 8u>& assets() const { return m_assets; }
	/// **Assets de dominio registrados** (manifiesto/INCBIN): sprite, música, sample y tilemap
	/// por nombre. Se liga al gestor de memoria la primera vez que se usa.
	eng::Assets& game_assets() {
		m_game_assets.bind(m_memmanager);
		return m_game_assets;
	}
	const eng::Assets& game_assets() const { return m_game_assets; }

	/// **Guardado D** (`app.save()`): los slots se escriben en caché RAM durante el juego y se
	/// persisten en `flush_saves()` al volver al SO. `save_read` admite caché o fichero (usar en
	/// `prestart` con DOS vivo; en mitad del juego solo slots ya cacheados). Devuelve bytes, `-1`
	/// inexistente, `-2` E/S, `-3` demasiado grande.
	s32 save_read(util::StringView name, eng::Span<eng::u8> dst) noexcept {
		auto& c = save_detail::cache();
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			auto& s = c.slots[i];
			if (!s.used || s.name[0] == '\0' || !save_detail::same_name(s.name, name)) continue;
			if (s.erased) return -1;
			if (dst.size() < s.len) return -3;
			for (u16 k = 0u; k < s.len; ++k) dst[k] = s.data[k];
			return static_cast<s32>(s.len);
		}
		char path[40] {};
		if (!save_detail::make_path(name, path)) return -2;
		const eng::os::FileHandle h = eng::os::file_open(path, eng::os::FileMode::Read);
		if (h == 0u) return -1;
		const eng::u32 sz = eng::os::file_size(h);
		if (sz > save_detail::kData) {
			eng::os::file_close(h);
			return -3;
		}
		u8 slot_idx = save_detail::kSlots;
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			if (!c.slots[i].used) { slot_idx = i; break; }
		}
		if (slot_idx >= save_detail::kSlots) {
			eng::os::file_close(h);
			return -2;
		}
		save_detail::Slot& slot = c.slots[slot_idx];
		const eng::s32 rd = eng::os::file_read_sync(
			h, eng::Span<eng::u8> {slot.data, static_cast<usize>(sz)}, 0u);
		eng::os::file_close(h);
		if (rd < 0 || static_cast<eng::u32>(rd) != sz) return -2;
		slot.used = true;
		slot.dirty = false;
		slot.erased = false;
		slot.len = static_cast<u16>(sz);
		for (usize k = 0u; k < save_detail::kName; ++k) slot.name[k] = '\0';
		for (usize k = 0u; k < name.size() && k < save_detail::kName - 1u; ++k) slot.name[k] = name[k];
		if (dst.size() < slot.len) return -3;
		for (u16 k = 0u; k < slot.len; ++k) dst[k] = slot.data[k];
		return static_cast<s32>(slot.len);
	}
	/// Escritura diferida de un slot en la caché RAM (se persiste en `flush_saves()`).
	s32 save_write(util::StringView name, eng::Span<const eng::u8> src) noexcept {
		if (src.size() > save_detail::kData || name.size() > 20u) return -3;
		auto& c = save_detail::cache();
		u8 slot_idx = save_detail::kSlots;
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			if (c.slots[i].used && save_detail::same_name(c.slots[i].name, name)) {
				slot_idx = i;
				break;
			}
		}
		if (slot_idx >= save_detail::kSlots) {
			for (u8 i = 0u; i < save_detail::kSlots; ++i) {
				if (!c.slots[i].used) { slot_idx = i; break; }
			}
		}
		if (slot_idx >= save_detail::kSlots) return -2;
		save_detail::Slot& slot = c.slots[slot_idx];
		for (usize k = 0u; k < save_detail::kName; ++k) slot.name[k] = '\0';
		for (usize k = 0u; k < name.size() && k < save_detail::kName - 1u; ++k) slot.name[k] = name[k];
		slot.len = static_cast<u16>(src.size());
		for (usize k = 0u; k < src.size(); ++k) slot.data[k] = src[k];
		slot.used = true;
		slot.dirty = true;
		slot.erased = false;
		return static_cast<s32>(src.size());
	}
	/// Marca un slot para borrar en `flush_saves()` (tombstone en caché).
	bool save_erase(util::StringView name) noexcept {
		auto& c = save_detail::cache();
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			if (c.slots[i].used && save_detail::same_name(c.slots[i].name, name)) {
				c.slots[i].erased = true;
				c.slots[i].dirty = true;
				c.slots[i].len = 0u;
				return true;
			}
		}
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			if (!c.slots[i].used) {
				auto& s = c.slots[i];
				for (usize k = 0u; k < save_detail::kName; ++k) s.name[k] = '\0';
				for (usize k = 0u; k < name.size() && k < save_detail::kName - 1u; ++k) s.name[k] = name[k];
				s.used = true;
				s.dirty = true;
				s.erased = true;
				s.len = 0u;
				return true;
			}
		}
		return false;
	}
	/// Persiste los slots sucios en `dh1:save_<nombre>.sav` (llamar con AmigaDOS vivo: tras
	/// `restore_system()` o en modo cooperativo). Los errores se ignoran sin romper el cierre.
	void flush_saves() noexcept {
		auto& c = save_detail::cache();
		for (u8 i = 0u; i < save_detail::kSlots; ++i) {
			auto& s = c.slots[i];
			if (!s.used || !s.dirty) continue;
			char path[40] {};
			usize nl = 0u;
			while (nl < save_detail::kName && s.name[nl] != '\0') ++nl;
			const util::StringView name {s.name, nl};
			if (!save_detail::make_path(name, path)) { s.dirty = false; continue; }
			if (s.erased) {
				(void)eng::os::file_delete(path);
				s.used = false;
				s.dirty = false;
				s.erased = false;
				continue;
			}
			char tmp[44] {};
			usize pl = 0u;
			while (path[pl] != '\0' && pl + 4u < sizeof(tmp)) {
				tmp[pl] = path[pl];
				++pl;
			}
			for (const char* ext = ".tmp"; *ext != '\0'; ++ext) tmp[pl++] = *ext;
			const eng::os::FileHandle h = eng::os::file_open(tmp, eng::os::FileMode::Write);
			if (h == 0u) continue;
			const eng::s32 wr = eng::os::file_write_sync(
				h, eng::Span<const eng::u8> {s.data, s.len}, 0u);
			eng::os::file_close(h);
			if (wr != static_cast<eng::s32>(s.len)) {
				(void)eng::os::file_delete(tmp);
				continue;
			}
			// AmigaDOS Rename no sobrescribe: si el destino ya existe se borra y se reintenta,
			// dejando el fichero previo intacto mientras el temporal se escribe completo.
			bool moved = eng::os::file_rename(tmp, path);
			if (!moved) {
				(void)eng::os::file_delete(path);
				moved = eng::os::file_rename(tmp, path);
			}
			if (moved) s.dirty = false;
		}
	}
	/// Arranques reales de BLTSIZE durante la última ejecución del plan.
	constexpr u32 blitter_starts() const { return m_blitter_starts; }
	/// **Reprogramaciones de estado común evitadas** en la última ejecución del plan: jobs cuya
	/// racha comparte `BLTCON*`/ventanas/módulos con el job anterior, de modo que el backend omite
	/// sus ~8 escrituras a custom (ver `submit_blit_job`). Es la métrica que mide el efecto de
	/// `FramePlan::sort_by_state()` (una escena de blits disjuntos con estados intercalados pasa de
	/// ~0 a ~(N - nº de estados) aciertos al agrupar).
	constexpr u32 blitter_common_hits() const { return m_blt_common_hits; }
	constexpr DebugOverlay& debug() { return m_debug; }

private:
	// Instaladores (no-plantilla): enlazan el slot con los globales del ISR y arman
	// los vectores de interrupción. El API público es tipado (referencias).
	void wait_vblank_run(void (*thunk)(void*, u16), void* user);
	void install_blitter_service(ServiceSlot& slot);
	[[nodiscard]] bool install_vblank_service(ServiceSlot& slot);
	[[nodiscard]] bool install_blit_service(ServiceSlot& slot);
	[[nodiscard]] bool install_timer_service(u16 latch, ServiceSlot& slot);
	[[nodiscard]] bool install_audio_service(ServiceSlot& slot);
	/// Cuerpo común de `execute_frame_plan` (encadena varios) y `blitter_submit` (uno):
	/// programa un `BlitJob`. `eor_open` mantiene la racha de líneas EOR entre jobs.
	bool submit_blit_job(const graphics::BlitJob& job, bool& eor_open);

	/// Ejecuta los jobs `[from, to)` con el mismo camino que el plan completo.
	bool execute_job_range(const graphics::FramePlan& plan, u8 from, u8 to, bool& eor_open);
	/// Caja y coste de un grupo consecutivo de BOBs que empieza en `first`.
	struct BobGroupSpan {
		u8 first = 0u;
		u8 end = 0u;
		u16 top = 0xffffu;
		u16 bottom = 0u;
		u32 words = 0u;
	};
	[[nodiscard]] BobGroupSpan bob_group_span(const graphics::FramePlan& plan, u8 first) const noexcept;
	/// Ejecuta el plan agrupando los BOBs; los grupos no seguros se omiten enteros.
	bool execute_frame_plan_groups(const graphics::FramePlan& plan, FramePlanExecution& result);
	void wait_bob_group(const BobGroupSpan& group, u16 display_start);
	/// Espera cooperativa a que el haz pase la caja de los BOBs (opt-in).
	void wait_bob_beam(const graphics::FramePlan& plan);

	Profile m_profile; ///< perfil de máquina configurado
	GameMemoryProfile m_game_memory = game_memory_a500; ///< presupuesto editable de la aplicación
	MemorySystem m_memory {}; ///< arenas (Chip/Slow/Frame) entregadas al engine
	MemoryReport m_memory_report {}; ///< informe de la reserva de memoria
	MemoryManager m_memmanager {}; ///< bancos tipados por uso (mismos buffers que las arenas)
	res::AssetRuntime<AssetCacheBackend, 8u> m_assets {}; ///< caché de assets + E/S
	eng::Assets m_game_assets {}; ///< assets de dominio (manifiesto/INCBIN)
	DebugOverlay m_debug {}; ///< overlay de debug (host/WinUAE)
	eng::audio::AudioSystem m_audio {}; ///< sistema de audio
	eng::audio::GameAudio m_game_audio {}; ///< capa de juego: banco por nombre + política + ducking
	eng::amiga::PaulaAudio m_paula {}; ///< escritura tipada de registros del backend Paula.
	volatile bool m_composition_playing = false; ///< Estado compartido entre el backend y el callback nivel 4.
	ServiceSlot m_blitter_slot {}; ///< servicio de espera de Blitter
	ServiceSlot m_vblank_slot {}; ///< servicio de VBlank
	ServiceSlot m_blit_slot {}; ///< servicio de fin de blit (IRQ de blit)
	bool m_vblank_sleep = true; ///< espera de VBlank: true = dormir en `Wait()`; false = activa
	ServiceSlot m_timer_slot {}; ///< servicio del timer de CIA
	ServiceSlot m_audio_slot {}; ///< servicio de la IRQ de audio (nivel 4, streaming)
	void* m_chip_alloc = nullptr; ///< bloque base de Chip RAM reservado
	u32 m_chip_alloc_size = 0; ///< tamaño (KB) del bloque de Chip RAM
	void* m_slow_alloc = nullptr; ///< bloque base de Slow RAM reservado
	u32 m_slow_alloc_size = 0; ///< tamaño (KB) del bloque de Slow RAM
	void* m_frame_alloc = nullptr; ///< bloque base de Frame scratch reservado
	u32 m_frame_alloc_size = 0; ///< tamaño (KB) del bloque de Frame scratch
	void* m_fast_alloc = nullptr; ///< bloque base de Fast RAM (CPU) reservado, si hay
	u32 m_fast_alloc_size = 0; ///< tamaño (KB) del bloque de Fast RAM
	u32 m_blitter_starts = 0; ///< contador de blits lanzados (diagnóstico)
	u32 m_blt_common_hits = 0; ///< reprogramaciones de estado común evitadas en el último plan
	FramePlanExecution m_last_plan_execution {};
	bool m_bob_beam_wait = false; ///< espera activa al haz (solo setup/depuración)
	/// **Caché del estado común del Blitter** (registros `BLTCON*`/ventanas/módulos): si un job
	/// consecutivo los comparte, se omiten sus escrituras a custom. La invalidan los caminos que
	/// programan los registros por su cuenta (línea/EOR/C2P) — ver `submit_blit_job`.
	bool m_blt_common_valid = false;
	u16 m_blt_con0 = 0;
	u16 m_blt_con1 = 0;
	u16 m_blt_afwm = 0;
	u16 m_blt_alwm = 0;
	s16 m_blt_amod = 0;
	s16 m_blt_bmod = 0;
	s16 m_blt_cmod = 0;
	s16 m_blt_dmod = 0;
	/// Estado del lote de BOBs no-inline (`blitter_or_bobs_begin/one/end`): delega en
	/// la misma implementacion `inline` de `blob.hpp` que usa el camino de coste cero.
	eng::amiga::OrBlobBatch m_or_bob {};
	eng::amiga::BlobBatch m_blob_run {}; ///< racha de blits en streaming (`blitter_blob_run_*`)
	// Estado del lote en curso de la cola por IRQ (`blitter_queue_*`).
	u16 m_q_con0 = 0, m_q_afwm = 0xffffu, m_q_alwm = 0xffffu, m_q_size = 0;
	s16 m_q_amod = 0, m_q_bmod = 0, m_q_cmod = 0, m_q_dmod = 0;
	bool m_q_cookie = false;
	eng::Block<eng::WorkTag> m_blit_queue_mem {}; ///< cola en RAM CPU-privada (Fast o Slow) si hay
	/// **Palabra de descarte** (2 B, Chip) para el primer píxel del trazador de líneas: en modo
	/// línea el primer píxel va por el canal **D**, y con `D = base del plano` la palabra acaba en
	/// la fila 0 del bitmap (visible). El relleno por plano la apunta aquí: se machaca en cada
	/// línea y no la lee nadie. Ver `blitter-line-subpixel-fill.md` §2.1.
	eng::Block<eng::MaskTag> m_line_trash {};
	/// true una vez que la primera copperlist ha tomado el control completo del
	/// display (INTENA/INTREQ/DMACON apagados e interrupciones del sistema
	/// congeladas). Las instalaciones posteriores son solo swaps de puntero.
	bool m_display_taken = false;

	/// Estado del **feeder asíncrono** de `FramePlan` (`execute_frame_plan_async`): plan vivo
	/// (no propietario), índice del próximo job y bandera de cadena activa. `m_async_busy` es
	/// `volatile`: la ISR de blit la baja al agotar la cadena.
	const graphics::FramePlan* m_async_plan = nullptr;
	volatile u16 m_async_next = 0u;
	volatile bool m_async_busy = false;
	bool m_async_service_installed = false;
	/// **Racha de estado fijo en curso** de la cadena async (`graphics::blob_run_from`): con
	/// `m_async_run_active`, los trabajos `[m_async_next, m_async_run_to)` comparten el lote
	/// `m_async_run_batch` (registros comunes programados una vez) y cada IRQ escribe solo el
	/// objeto siguiente. La clasificación es la MISMA que usa la vía síncrona.
	bool m_async_run_active = false;
	u16 m_async_run_to = 0u; ///< índice final (exclusivo) de la racha en curso
	graphics::BlobOp m_async_run_op = graphics::BlobOp::Or; ///< operación del lote de la racha
	eng::amiga::BlobBatch m_async_run_batch {}; ///< lote de estado fijo de la racha async en curso
	/// Programa el trabajo `index` de la cadena async: si abre una racha homogénea (≥2 objetos)
	/// arranca el lote de estado fijo (`begin` + primer objeto); si no, va por el encoder
	/// genérico (`blitter_submit`). Debe llamarse con el gate de IRQ armado por el llamador.
	[[nodiscard]] bool async_program_job(const graphics::FramePlan& plan, u16 index);
	/// Escribe el objeto `j` de la racha async en curso (el blit anterior ya terminó: lo
	/// garantiza la IRQ de fin de blit que encadena).
	void async_run_one(const graphics::BlitJob& j);
	/// Índice del próximo aviso de `m_async_plan` por disparar; callback de aviso (IRQ-safe).
	u8 m_async_notify_next = 0u;
	ChainNotifyFn m_chain_notify = nullptr;
	void* m_chain_notify_ctx = nullptr;
	/// Dispara los avisos cuyo punto (`after_jobs`) ya alcanzó la cadena. Solo desde la ISR.
	void fire_due_notifies() noexcept;
	/// Programa el próximo job de la cadena async (llamado desde la ISR de blit). `true` si
	/// quedan jobs; `false` cuando la cadena termina.
	static void frame_plan_async_step(AmigaBackend& self, eng::u16 vpos);
	/// Gate de la IRQ BLIT durante la programación de un job async: desarma BLIT en INTENA y
	/// limpia el latch; al rearmar, un job multi-plano entrega **una sola** IRQ (bug 3 de 066).
	void blit_irq_gate_begin() noexcept;
	void blit_irq_gate_end() noexcept;
};

} // namespace eng::amiga
