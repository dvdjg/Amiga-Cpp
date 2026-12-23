#pragma once

/// \file host_hud.hpp
/// **HUD de depuración del host** reutilizable: nombre + número de demo, versión,
/// contador de frames renderizados y fps. Lo compone WinUAE en el lado host
/// (`app.debug().text`) y no consume bitplanes ni DMA del Amiga.
///
/// El coste **guest** de `tick` es una resta y una comparación por frame (~10-15
/// ciclos; la división solo al cerrar la ventana de 1 s). `draw` cruza a la UaeLib
/// del host (`support/gcc8_c_support.c:231`, `debug_cmd`) y esa llamada puede
/// hacer perder un VBlank: no es coste de CPU emulada, es latencia del host. El
/// camino recomendado es `tick` cada frame y `draw` a baja cadencia (p. ej. cada
/// 128 frames; con audio activo, `draw` cada 8 frames tumbaba `500_caverna` a
/// 44,4 fps y cada 128 da 49,65; DT-052). `clear=false` no borra el texto
/// anterior (la capa de texto del host no tiene fondo): úsalo solo si el overlay
/// ya se limpia por otra vía.
///
/// Es la vía recomendada por `AGENTS.md` §0 y `API_ERGONOMICS.md` §6; las demos no
/// duplican el formato ni el cálculo de fps.

#include <eng/core/types/types.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>

namespace eng::debug {

/// Estado y formato del HUD de host. El llamador conserva una instancia y llama a
/// `draw` una vez por frame (o con el frame renderizado que quiera mostrar).
class HostHud {
public:
	/// Actualiza solo la ventana de fps, sin escribir el overlay. Permite
	/// llamar cada frame aunque el texto se redibuje a menor cadencia; así el
	/// cálculo de fps no se degrada por actualizar el HUD cada N frames.
	/// \param frame contador de frames renderizados.
	/// \param cycle_now reloj PAL (`prof_clock()`); `0` desactiva la ventana.
	void tick(eng::u32 frame, eng::u32 cycle_now) noexcept {
		eng::u32 fps10 = 0u;
		if (m_fps.update(frame, cycle_now, fps10)) {
			m_fps10 = fps10;
			m_fps_valid = true;
		}
	}

	/// Arranca la ventana de fps con un frame conocido (normalmente el de
	/// `mark_ready`) para que el primer `tick` no parezca una medida real de
	/// 0,0 fps. Mientras no cierre la primera ventana, `draw` muestra `--.-`.
	/// \param frame contador de frames que corresponde al instante de arranque.
	/// \param cycle_now reloj PAL (`prof_clock()`); `0` deja la ventana inactiva.
	void seed(eng::u32 frame, eng::u32 cycle_now) noexcept {
		m_fps.reset(frame, cycle_now);
		m_fps10 = 0u;
		m_fps_valid = false;
	}

	/// Escribe el HUD en el overlay de depuración del host.
	/// \tparam DebugOverlay tipo con `clear()` y `text(x,y,texto,rgb)` (p. ej. el
	///         `DebugOverlay` del backend Amiga).
	/// \param dbg       overlay de destino; se limpia si `clear` es `true`.
	/// \param name      nombre corto de la demo/juego (incluye su número).
	/// \param version   versión `major.minor.build` (el build lo inyecta el build script).
	/// \param frame     contador de frames **renderizados** (no VBlanks del bucle).
	/// \param cycle_now reloj de ciclos PAL (`prof_clock()`); `0` desactiva el cálculo
	///                  de fps y deja el último valor.
	/// \param stats     línea opcional de telemetría propia; `nullptr`/vacío = sin línea.
	/// \param clear     `true` limpia el overlay antes de escribir; `false` no limpia
	///                  (respeta otra telemetría, pero el texto anterior no se borra:
	///                  la capa de texto del host no tiene fondo).
	template <class DebugOverlay>
	void draw(DebugOverlay& dbg, const char* name, const Version& version, eng::u32 frame,
		  eng::u32 cycle_now, const char* stats = nullptr, bool clear = true) noexcept {
		tick(frame, cycle_now);
		char label[16] {};
		const eng::u8 len = version_label(version, label, static_cast<eng::u8>(sizeof(label)));
		if (clear) {
			dbg.clear();
		}
		// Una sola línea y una sola primitiva: el overlay de WinUAE recorta
		// peor las líneas apiladas al redimensionar. El separador `|` mantiene
		// toda la información útil (nombre, frame/fps, telemetría) visible.
		m_block.clear();
		m_block << (name != nullptr ? name : "") << ' '
			<< eng::util::StringView(label, len)
			<< " | F" << frame << ' ';
		if (m_fps_valid) {
			m_block << eng::util::scaled(m_fps10, 1u);
		} else {
			m_block << "--.-";
		}
		m_block << "FPS";
		if (stats != nullptr && *stats != '\0') {
			m_block << " | " << stats;
		}
		dbg.text(kMarginX, kMarginY, m_block.c_str(), 0xffffffu);
	}

	/// Última estimación de fps ×10 (p. ej. 275 = 27,5 fps); 0 hasta la primera ventana.
	[[nodiscard]] constexpr eng::u32 fps10() const noexcept { return m_fps10; }
	/// Texto exacto enviado en el ?ltimo `draw` (vista no propietaria).
	[[nodiscard]] constexpr eng::util::StringView last_text() const noexcept {
		return m_block.view();
	}
	/// `true` si el ?ltimo texto se trunc? por capacidad; nunca escribe fuera.
	[[nodiscard]] constexpr bool last_draw_truncated() const noexcept {
		return m_block.truncated();
	}

	/// Margen seguro del HUD de una línea.
	static constexpr eng::s16 kMarginX = 24;
	static constexpr eng::s16 kMarginY = 8;
	/// Capacidad de la linea unica; `TextLine` trunca de forma segura si no cabe.
	static constexpr eng::usize kTextCapacity = 256u;

private:
	HudFpsWindow m_fps {};          ///< ventana de ~1 s para fps10
	eng::u32 m_fps10 = 0u;          ///< última estimación fps ×10
	bool m_fps_valid = false;       ///< ya se cerró al menos una ventana
	eng::util::TextLine<kTextCapacity> m_block {}; ///< línea única enviada al overlay
};

} // namespace eng::debug
