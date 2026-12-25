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

#if defined(ENG_AMIGA)
#include <eng/platform/amiga/entry.hpp>
#endif

namespace eng::detail {

/// Adapta el juego D al contrato del `App`: inicializa el audio antes de `demo.init`, reenvía
/// los ganchos opcionales y (en Amiga) marca el estado listo tras el `init` para que el runner
/// pueda capturar sin que el juego conozca el `RunStatus`.
/// \tparam Demo tipo del juego (con `init`/`update`/`render` opcionales que reciben `auto& app`).
template <class Demo>
class GameApiHost {
public:
	/// Guarda la referencia al juego (no lo posee; el llamador lo mantiene vivo).
	/// \param demo instancia del juego.
	explicit GameApiHost(Demo& demo) noexcept : m_demo(demo) {}

	/// Inicializa el audio del motor (perfil de juego, idempotente) y llama al `init` del juego.
	/// \param app fachada del `App`.
	void init(auto& app) {
		(void)app.audio_init();
		if constexpr (requires { m_demo.init(app); }) {
			m_demo.init(app);
		}
#if defined(ENG_AMIGA)
		::eng::amiga::mark_ready();
#endif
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
		if constexpr (requires { m_demo.render(app); }) {
			m_demo.render(app);
		}
	}

private:
	Demo& m_demo; ///< juego observado (no propietario).
};

#if !defined(ENG_AMIGA)

/// Número de frames que ejecuta `run_game` en host/contrato (acotado para que los ejemplos
/// puedan terminar y comprobar su estado sin emulador ni bucle infinito).
inline constexpr u32 kHostContractFrames = 12u;

/// **Música de host** del contrato: acuse de recibo para `App::play_music`.
struct HostAudio {
	/// Acepta cualquier música de host (todas las del manifiesto simulado existen).
	/// \param track identificador simbólico devuelto por `HostAssets::music`.
	/// \return siempre `true` en el contrato de host.
	bool play_music(int track) noexcept {
		(void)track;
		return true;
	}
	/// Detiene la música de host (no-op).
	void stop_music() noexcept {}
};

/// **SFX de host** del contrato: banco simulado por nombre para `App::play_sfx`.
struct HostGameAudio {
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
#if defined(ENG_AMIGA)
	detail::GameApiHost<Demo> host {game};
	return ::eng::amiga::run_demo(host, display, ::eng::amiga::VblankWait::Active);
#else
	detail::HostBackend backend {};
	detail::GameApiHost<Demo> host {game};
	App<detail::HostBackend, detail::GameApiHost<Demo>> app {backend, host};
	(void)app.set_display(display);
	app.run(detail::kHostContractFrames);
	return 0;
#endif
}

} // namespace eng
