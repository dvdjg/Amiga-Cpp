#pragma once

/// \file game_api_runtime.hpp
/// **Arranque del contrato D de juego** (`eng::run_game`): el `main` mínimo del juego declara su
/// `GameDisplay`, crea su objeto de juego y llama `eng::run_game(game, display)`; el engine
/// prepara memoria/display, inicializa el audio con el perfil de juego recomendado, conduce la
/// pila de escenas y el bucle de frames, y marca el estado listo para el runner. El juego no
/// nombra el backend, la plataforma ni la memoria.
///
/// En Amiga (`ENG_AMIGA`) delega en el bootstrap de plataforma con el modo de espera de VBlank
/// validado para juegos; en compilación de host/contrato ejecuta un número acotado de frames
/// con un backend mínimo para verificar tipos y ciclo de vida sin emulador.
///
/// ```cpp
/// struct MyGame { /* init/update/render o escenas empujadas en init */ };
/// int main() {
///     eng::GameDisplay display {};              // geometría/paleta por defecto del contrato
///     MyGame game {};
///     return eng::run_game(game, display);
/// }
/// ```

#include <eng/api/game.hpp>
#include <eng/api/game_api_types.hpp>
#include <eng/api/display.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>

#if defined(ENG_AMIGA)
#include <eng/platform/amiga/entry.hpp>
#include <eng/platform/amiga/input_poll.hpp>
#endif

#if defined(ENG_AMIGA)
/// **Gancho débil** que la unidad generada del manifiesto del juego puede definir para registrar
/// sus assets en el `Assets` del backend antes de `init` (GAP-021): si existe, `run_game` lo llama
/// con el registro del backend; si no, se omite. Se declara solo en Amiga (el host de contrato no
/// enlaza manifiestos).
extern "C" bool eng_game_register_assets(void* assets) ENG_WEAK;
#endif

namespace eng::detail {

/// Adapta el juego D al contrato del `App`: inicializa el audio antes de `demo.init`, registra
/// el manifiesto generado si existe, instala los ganchos de frame (sondeo de entrada y overlay de
/// depuración del host en Amiga) y marca el estado listo tras el `init` para que el runner pueda
/// capturar sin que el juego conozca el `RunStatus`.
/// \tparam Demo tipo del juego (con `init`/`update`/`render` opcionales que reciben `auto& app`).
template <class Demo>
class GameApiHost {
public:
	/// Guarda la referencia al juego (no lo posee; el llamador lo mantiene vivo) y toma la
	/// identidad del overlay de host del display declarado.
	/// \param demo instancia del juego.
	/// \param display display declarado por el juego (inválido = sin identidad).
	explicit GameApiHost(Demo& demo, eng::Ref<const GameDisplay> display = {}) noexcept
		: m_demo(demo) {
		if (display.valid()) {
			const GameDisplay& d = *display;
			m_version.major = d.version_major;
			m_version.minor = d.version_minor;
			const char* name = (d.name != nullptr && d.name[0] != '\0') ? d.name : "GAME";
			m_label << name;
			if (d.number != 0u) {
				m_label << ' ' << d.number;
			}
		} else {
			m_label << "GAME";
		}
	}

	/// Inicializa el audio del motor (perfil de juego, idempotente), registra el manifiesto de
	/// assets si la unidad generada lo aporta, instala los ganchos de frame y llama al `init`
	/// del juego.
	/// \param app fachada del `App`.
	void init(auto& app) {
#if defined(ENG_AMIGA)
		using AppT = eng::util::remove_reference_t<decltype(app)>;
		m_app = static_cast<void*>(&app);
#endif
#if defined(ENG_AMIGA)
		// **Perfil de audio de juego (DEC-009, revisado en R2)**: música P61/Protracker en
		// AUD1..AUD3 + mezclador SW de SFX en AUD0 (`AudioMode::Game`). Con las optimizaciones
		// de R1 (DT-058) y `clear_box` con máscaras (DT-059), 700_arkanoid sostiene 50 Hz con
		// mixer y SFX activos: 49,66 fps de mediana, 6/6 ventanas y dispersión 0,48 en 60 s;
		// `define_sfx`/`play_sfx` devuelven canal >= 0. El juego no cambia sus llamadas.
		(void)app.audio_init(eng::audio::audio_config_for(eng::audio::AudioMode::Game));
		register_manifest_assets(app);
		install_hooks<AppT>(app);
#else
		(void)app.audio_init();
#endif
		if constexpr (requires { m_demo.init(app); }) {
			m_demo.init(app);
		}
#if defined(ENG_AMIGA)
		::eng::amiga::mark_ready();
#endif
	}
	/// **Pre-arranque D (AmigaDOS vivo):** si el juego declara `prestart(auto& app)`, se llama
	/// antes del takeover/`App::start()`; es el sitio seguro para `app.save().read(...)` o
	/// cargas que usan DOS. En host/contrato no se llama (no hay takeover).
	/// \param app fachada del `App`.
	void prestart(auto& app) {
		if constexpr (requires { m_demo.prestart(app); }) {
			m_demo.prestart(app);
		}
	}

	/// Reenvía el `update` del juego si lo implementa.
	/// \param app fachada del `App`.
	void update(auto& app) {
		if constexpr (requires { m_demo.update(app); }) {
			m_demo.update(app);
		}
	}
	/// Reenvía el `render` del juego si lo implementa.
	/// \param app fachada del `App`.
	void render(auto& app) {
		if constexpr (requires { app.draw_background_layers(); }) {
			(void)app.draw_background_layers();
		}
		if constexpr (requires { m_demo.render(app); }) {
			m_demo.render(app);
		}
	}

private:
#if defined(ENG_AMIGA)
	/// Cadencia del overlay de host: `draw` cruza a UaeLib del host y con audio activo a cada 8
	/// frames tumbaba `500_caverna` a 44,4 fps; cada 128 da 49,65 (DT-052). El primer `draw` se
	/// retrasa a `kHudFirstDraw` frames para que la ventana de fps ya tenga una medida real.
	static constexpr u32 kHudFirstDraw = 60u;
	static constexpr u32 kHudDrawInterval = 128u;

	/// Registra los assets del manifiesto generado del juego en el `Assets` del backend.
	/// \tparam AppT tipo concreto del `App`.
	/// \param app fachada del `App` (se usa `game_assets()` si el backend lo expone).
	template <class AppT>
	void register_manifest_assets(AppT& app) noexcept {
		if (eng_game_register_assets == nullptr) {
			return;
		}
		if constexpr (requires { app.game_assets(); }) {
			(void)eng_game_register_assets(static_cast<void*>(&app.game_assets()));
		}
	}
	/// Instala los ganchos de frame del `App` (sondeo de entrada y overlay de host).
	/// \tparam AppT tipo concreto del `App`.
	/// \param app fachada del `App`.
	template <class AppT>
	void install_hooks(AppT& app) noexcept {
		if constexpr (requires(AppT& a) { a.set_frame_hooks(typename AppT::FrameHooks {}); }) {
			typename AppT::FrameHooks hooks {};
			hooks.ctx = static_cast<void*>(this);
			hooks.before_update = &GameApiHost::before_update_thunk<AppT>;
			hooks.after_render = &GameApiHost::after_render_thunk<AppT>;
			app.set_frame_hooks(hooks);
		}
	}
	/// Thunk de `before_update`: sondea la entrada de plataforma del frame.
	/// \tparam AppT tipo concreto del `App`.
	/// \param ctx instancia de `GameApiHost` (contexto opaco).
	template <class AppT>
	static void before_update_thunk(void* ctx) {
		auto& self = *static_cast<GameApiHost*>(ctx);
		auto& app = *static_cast<AppT*>(self.m_app);
		self.poll_input(app);
	}
	/// Thunk de `after_render`: actualiza/redibuja el overlay de depuración del host.
	/// \tparam AppT tipo concreto del `App`.
	/// \param ctx instancia de `GameApiHost` (contexto opaco).
	template <class AppT>
	static void after_render_thunk(void* ctx) {
		auto& self = *static_cast<GameApiHost*>(ctx);
		auto& app = *static_cast<AppT*>(self.m_app);
		self.update_host_hud(app);
	}
	/// Rellena pad0/pad1, ratón y teclado del `Input` D directamente del hardware (sin que el
	/// juego sondee).
	/// \tparam AppT tipo concreto del `App`.
	/// \param app fachada del `App`.
	template <class AppT>
	void poll_input(AppT& app) {
		if constexpr (requires { app.input(); }) {
			::eng::amiga::poll_input(app.input());
			::eng::amiga::poll_mouse(app.input().mouse, m_mouse);
			::eng::amiga::poll_keyboard(m_keyboard);
			app.input().keys.pending = m_keyboard.pending;
			app.input().keys.held = m_keyboard.held;
		}
	}
	/// Actualiza la ventana de fps cada frame y dibuja el overlay de host (identidad, frame y
	/// fps) a baja cadencia en el overlay del backend.
	/// \tparam AppT tipo concreto del `App`.
	/// \param app fachada del `App`.
	template <class AppT>
	void update_host_hud(AppT& app) {
		if constexpr (requires(AppT& a) { a.debug(); }) {
			const u32 frame = app.frame();
			const u32 now = eng::debug::prof_clock();
			const bool draw_now = m_hud_ticks == kHudFirstDraw ||
					      (m_hud_ticks > kHudFirstDraw &&
					       ((m_hud_ticks - kHudFirstDraw) % kHudDrawInterval) == 0u);
			if (draw_now) {
				m_hud.draw(app.debug(), m_label.c_str(), m_version, frame, now);
			} else {
				m_hud.tick(frame, now);
			}
			++m_hud_ticks;
		}
	}
#else
	/// Registro de manifiesto: no-op en host (los ejemplos de contrato no enlazan manifiestos).
	/// \tparam AppT tipo concreto del `App`.
	/// \param app fachada del `App` (sin uso).
	template <class AppT>
	void register_manifest_assets(AppT&) noexcept {}
#endif

	Demo& m_demo;                       ///< juego observado (no propietario).
	eng::debug::HostHud m_hud {};       ///< ventana de fps y línea del overlay de host.
	eng::debug::Version m_version {};   ///< versión mostrada (major/minor del display + build).
	eng::util::TextLine<40> m_label {}; ///< etiqueta "NOMBRE número" del overlay de host.
#if defined(ENG_AMIGA)
	void* m_app = nullptr;                  ///< `App` concreto del juego (contexto de los thunks).
	u32 m_hud_ticks = 0u;                   ///< frames procesados para la cadencia del overlay.
	eng::amiga::MousePollState m_mouse {};  ///< contador anterior para los deltas del ratón.
	eng::amiga::KeyboardState m_keyboard {}; ///< estado del teclado sintético (scancode pendiente).
#endif
};

#if !defined(ENG_AMIGA)

/// Número de frames que ejecuta `run_game` en host/contrato (acotado para que los ejemplos
/// puedan terminar y comprobar su estado sin emulador ni bucle infinito).
inline constexpr u32 kHostContractFrames = 12u;

/// **Música de host** del contrato: acuse de recibo para `App::play_music`.
struct HostAudio {
	bool playing = false; ///< estado simbólico de música para `App::music_playing`.
	/// Acepta cualquier música de host (todas las del manifiesto simulado existen).
	/// \param track identificador simbólico devuelto por `HostAssets::music`.
	/// \return siempre `true` en el contrato de host.
	bool play_music(int track) noexcept {
		(void)track;
		playing = true;
		return true;
	}
	/// Detiene la música de host.
	void stop_music() noexcept { playing = false; }
	/// `true` si el contrato de host tiene música activa.
	[[nodiscard]] bool music_playing() const noexcept { return playing; }
};

/// **SFX de host** del contrato: banco simulado por nombre para `App::play_sfx`.
struct HostGameAudio {
	u8 master_volume = 64u;
	u8 music_volume = 64u;
	u8 sfx_volume = 64u;
	/// `true` para cualquier nombre (el manifiesto simulado tiene todos los SFX).
	/// \param name nombre lógico del SFX.
	[[nodiscard]] bool has(util::StringView name) const noexcept {
		(void)name;
		return true;
	}
	/// Acepta un disparo de SFX y devuelve un canal simbólico.
	/// \param name nombre lógico del SFX.
	/// \param frame índice de frame del `App` (no se usa en host).
	/// \return canal simbólico 0.
	eng::s32 play(util::StringView name, eng::u32 frame) noexcept {
		(void)name;
		(void)frame;
		return 0;
	}
	/// Avance por frame del banco de SFX (no-op en host).
	/// \param frame índice de frame del `App`.
	void update(eng::u32 frame) noexcept { (void)frame; }
	/// Volumen maestro simulado (0..64).
	void set_master_volume(u8 volume) noexcept { master_volume = volume; }
	/// Volumen de música simulado (0..64).
	void set_music_volume(u8 volume) noexcept { music_volume = volume; }
	/// Volumen de SFX simulado (0..64).
	void set_sfx_volume(u8 volume) noexcept { sfx_volume = volume; }
};

/// **Assets de host** del contrato: manifiesto simulado que responde a las consultas de
/// `GameAssets` sin ficheros ni memoria Chip (valida compilación y ejecución del flujo D).
struct HostAssets {
	/// Música simbólica por nombre (siempre existe en host).
	/// \param name nombre lógico del asset.
	[[nodiscard]] int music(util::StringView name) const noexcept {
		(void)name;
		return 1;
	}
	/// `true` para cualquier nombre en el manifiesto simulado de host.
	/// \param name nombre lógico del asset.
	[[nodiscard]] bool has(util::StringView name) const noexcept {
		(void)name;
		return true;
	}
	/// Sprite vacío en host (la validez de arte se verifica en target con assets cocinados).
	/// \param name nombre lógico del asset.
	[[nodiscard]] Sprite sprite(util::StringView name) const noexcept {
		(void)name;
		return Sprite {};
	}
	/// Tilemap vacío en host (la geometría real se verifica en target con el manifiesto).
	/// \param name nombre lógico del asset.
	[[nodiscard]] playfield::TilemapView tilemap(util::StringView name) const noexcept {
		(void)name;
		return playfield::TilemapView {};
	}
	/// Paleta simulada de host: dos palabras RGB444 válidas para ejercitar la conversión.
	/// \param name nombre lógico del asset.
	[[nodiscard]] Span<const u16> palette(util::StringView name) const noexcept {
		(void)name;
		static constexpr u16 kHostPalette[2] = {0x00fu, 0x0f0u};
		return Span<const u16> {kHostPalette, 2u};
	}
	/// Bitmap vacío en host (la geometría real se verifica en target con el manifiesto).
	/// \param name nombre lógico del asset.
	[[nodiscard]] graphics::ChipBitmapView<PlaneTag> bitmap(
		util::StringView name) const noexcept {
		(void)name;
		return {};
	}
};

/// **Backend mínimo de host** para ejecutar `App` sin emulador: bucle de frames, audio y assets
/// simulados del contrato D. No compone display ni dibuja píxeles (eso se valida en target).
struct HostBackend {
	HostAudio mixer {};      ///< vista de audio simulada.
	HostGameAudio sfx {};    ///< banco de SFX simulado.
	HostAssets table {};     ///< manifiesto de assets simulado.

	/// Arranque del backend de host (no-op).
	void boot() noexcept {}
	/// Capacidades de efectos del host simulado: sin framebuffer ni paleta HW (solo valida
	/// tipos/ciclo de vida del contrato).
	[[nodiscard]] EffectCaps effect_caps() const noexcept { return EffectCaps {}; }
	/// Espera de VBlank de host (no-op).
	void wait_vblank() noexcept {}
	/// Variante con bombeo de fondo: el host no tiene tareas de plataforma; ignora el callback.
	/// \tparam F tipo del callback de bombeo.
	/// \tparam P tipo del contexto del callback.
	/// \param fn callback de fondo (no se invoca).
	/// \param ctx contexto del callback (no se usa).
	template <class F, class P>
	void wait_vblank(F fn, P ctx) noexcept {
		(void)fn;
		(void)ctx;
	}
	/// Arranca el audio de host (siempre disponible).
	/// \return `true`.
	bool audio_init() noexcept { return true; }
	/// Instalación de lista de visualización de host (no-op; el host no dibuja).
	/// \tparam V vista de la lista de visualización que pide el motor.
	/// \param list lista de visualización (no se usa en host).
	template <class V>
	void takeover_display(V list) noexcept { (void)list; }
	/// Instalación de lista de visualización por la vía de capas (no-op en host).
	/// \tparam V vista de la lista de visualización que pide el motor.
	/// \param list lista de visualización (no se usa en host).
	template <class V>
	void install_copper_list(V list) noexcept { (void)list; }
	/// Instalación del raster de escena (no-op en host).
	/// \tparam S tipo de escena compuesta del motor.
	/// \param scene escena compuesta (no se usa en host).
	template <class S>
	void install_raster(S& scene) noexcept { (void)scene; }
	/// \return vista de audio simulada.
	[[nodiscard]] HostAudio& audio() noexcept { return mixer; }
	/// \return banco de SFX simulado.
	[[nodiscard]] HostGameAudio& game_audio() noexcept { return sfx; }
	/// \return manifiesto de assets de dominio simulado.
	[[nodiscard]] HostAssets& game_assets() noexcept { return table; }
	/// \return manifiesto de assets simulado (ruta legacy).
	[[nodiscard]] HostAssets& assets() noexcept { return table; }
	/// Registro de política de SFX por nombre: siempre aceptado en host.
	/// \param name nombre lógico del SFX.
	/// \param spec política de disparo (no se usa en host).
	/// \return `true`.
	bool define_sfx_asset(util::StringView name, eng::audio::SfxSpec spec) noexcept {
		(void)name;
		(void)spec;
		return true;
	}

	/// Slot de guardado simulado de host (`SaveStore`): nombre + bytes persistidos.
	static constexpr u8 kSaveSlots = 4u;
	struct HostSaveSlot {
		char name[SaveStore::kMaxName + 1u] {};
		u8 data[SaveStore::kHeaderBytes + SaveStore::kMaxBytes] {};
		u16 len = 0u;
		bool used = false;
	};
	HostSaveSlot saves[kSaveSlots] {};

	/// Busca un slot de guardado por nombre en la caché simulada de host.
	/// \param n nombre lógico del slot.
	/// \return índice en `saves` o `kSaveSlots` si no existe.
	u8 find_save(util::StringView n) const noexcept {
		for (u8 i = 0u; i < kSaveSlots; ++i) {
			if (!saves[i].used || saves[i].name[0] == '\0') continue;
			usize j = 0u;
			while (j < n.size() && saves[i].name[j] != '\0' && saves[i].name[j] == n[j]) ++j;
			if (j == n.size() && saves[i].name[j] == '\0') return i;
		}
		return kSaveSlots;
	}
	/// Lectura simulada de un slot: `-1` no existe, `-3` no cabe en `dst`, o bytes leídos.
	s32 save_read(util::StringView name, Span<u8> dst) noexcept {
		const u8 idx = find_save(name);
		if (idx >= kSaveSlots) return -1;
		const HostSaveSlot& s = saves[idx];
		if (dst.size() < s.len) return -3;
		for (u16 i = 0u; i < s.len; ++i) dst[i] = s.data[i];
		return static_cast<s32>(s.len);
	}
	/// Escritura simulada de un slot (memoria del proceso host; sin disco).
	s32 save_write(util::StringView name, Span<const u8> src) noexcept {
		if (src.size() > SaveStore::kHeaderBytes + SaveStore::kMaxBytes) return -3;
		u8 idx = find_save(name);
		if (idx >= kSaveSlots) {
			for (u8 i = 0u; i < kSaveSlots; ++i) {
				if (!saves[i].used) { idx = i; break; }
			}
		}
		if (idx >= kSaveSlots) return -2;
		HostSaveSlot& s = saves[idx];
		s.used = true;
		for (usize i = 0u; i <= SaveStore::kMaxName; ++i) s.name[i] = '\0';
		for (usize i = 0u; i < name.size() && i < SaveStore::kMaxName; ++i) s.name[i] = name[i];
		s.len = static_cast<u16>(src.size());
		for (usize i = 0u; i < src.size(); ++i) s.data[i] = src[i];
		return static_cast<s32>(src.size());
	}
	/// Borrado simulado idempotente.
	bool save_erase(util::StringView name) noexcept {
		const u8 idx = find_save(name);
		if (idx >= kSaveSlots) return true;
		HostSaveSlot& s = saves[idx];
		s.used = false;
		s.len = 0u;
		s.name[0] = '\0';
		return true;
	}
};

#endif // !ENG_AMIGA

} // namespace eng::detail

namespace eng {

/// **Arranque de un juego D**: ejecuta el ciclo completo del contrato (memoria/display del
/// motor, audio con el perfil de juego, pila de escenas, `update`/`render` por frame y señal de
/// listo del runner). Es el único punto de entrada que necesita el `main` del juego; no
/// devuelve mientras el juego corre en Amiga (devuelve el código de salida si el arranque
/// terminase). En host/contrato ejecuta `detail::kHostContractFrames` frames y devuelve 0.
/// \tparam Demo tipo del juego (objeto con `init`/`update`/`render` opcionales que reciben
/// `auto& app`, o que empuja escenas en `init`).
/// \param game instancia del juego (la posee el `main`; debe sobrevivir a la llamada).
/// \param display descripción declarativa del display (geometría/paleta del contrato D).
/// \return código de salida para `main` (0 en el camino normal de host; en Amiga lo fija el
/// bootstrap de plataforma).
template <class Demo>
int run_game(Demo& game, const GameDisplay& display) {
	detail::GameApiHost<Demo> host {game, &display};
#if defined(ENG_AMIGA)
	// **Layout interleaved del display D** (decisión S/P): los sprites cookie-cut de la API D
	// usan hoja par interleaved (`InterleavedPair`), que se blitea en un solo job sobre bitplanes
	// intercalados; el juego declara geometría/paleta y no nombra el layout.
	GameDisplay resolved = display;
	resolved.layout = eng::graphics::PlaneLayout::Interleaved;
	return ::eng::amiga::run_demo(host, resolved, ::eng::amiga::VblankWait::Active);
#else
	detail::HostBackend backend {};
	App<detail::HostBackend, detail::GameApiHost<Demo>> app {backend, host};
	host.prestart(app);
	(void)app.set_display(display);
	app.run(detail::kHostContractFrames);
	return 0;
#endif
}

/// **Arranque de un juego D con escenario de scroll** (`run_stage_game`): variante de
/// `run_game` para juegos que declaran `StageSurface`/`BackgroundLayer` y se conducen por un
/// host de escenario (`ScrollStageHost` sobre `BitmapStage`/`TilemapWorld`/`DpfWorld`/
/// `XlimitedScene`), sin mezclar `Screen` planar con el bitmap del escenario. La firma queda
/// fijada por F0 del `ROADMAP_DISPLAY_PORTABLE`; la implementación la aporta F1
/// (`eng/api/game_stage_runtime.hpp`). En host/contrato ejecuta `detail::kHostContractFrames`
/// frames y devuelve 0, igual que `run_game`.
/// \tparam Game tipo del juego de escenario (`init`/`update`/`render` opcionales que reciben
/// `auto& app`, el mismo *duck typing* que `run_game`).
/// \param game instancia del juego (la posee el `main`; debe sobrevivir a la llamada).
/// \param display descripción declarativa del display (geometría/paleta del contrato D).
/// \return código de salida para `main` (0 en el camino normal de host; en Amiga lo fija el
/// bootstrap de plataforma).
template <class Game>
int run_stage_game(Game& game, const GameDisplay& display);

} // namespace eng
