#pragma once

/// \file strip.hpp
/// **Presentador de franja del HUD** (`eng::hud`): materializa la lista de `HudDrawOp` sobre un
/// `CanvasPlayfield` (Chip) con `Surface`, con recorte a la banda. Es la **ruta CPU de referencia**
/// de H1 (`ROADMAP_HUD.md`): el compositor de escena publica la banda (split de `ModeSwitchZone`);
/// este presentador no toca registros ni conoce el chipset. Diseño: `HUD_SYSTEM.md` §6.3.
///
/// **Coste y camino incremental.** `apply()`/`clear()` son la ruta de pintado completo (setup o
/// cambio de escena). Para valores que cambian en caliente (marcadores, vidas, tiempo) el
/// presentador ofrece `HudTextRow<MaxChars>` (envuelve `playfield::DiffText`): pinta **sólo las
/// celdas de 16 px cuyo par de glifos cambió** sobre la fila ya dibujada, sin limpiar la franja
/// ni repintar las etiquetas estáticas. `clear()` escribe el lienzo directamente (no pasa por el
/// `Rasterizer` genérico) para que su coste sea O(bytes) aun en 4 planos.
///
/// Verificación: **HOST-468** (H1) y **HOST-536** (limpieza rápida + `HudTextRow` incremental).
/// La demo `302_hud_band` ejercita la banda en hardware (franja de 2 planos con paleta propia,
/// deltas y presupuesto de 1 campo).

#include <eng/core/types/box.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/canvas_playfield.hpp>
#include <eng/field/diff_text.hpp>
#include <eng/field/surface.hpp>
#include <eng/hud/model.hpp>

namespace eng::hud {

/// Configuración de la franja: geometría del lienzo y color de fondo lógico.
struct HudStripConfig {
	eng::u16 width = 320u;  ///< ancho de la banda en píxeles
	eng::u16 height = 48u;  ///< alto de la banda en líneas (canónico inferior: 48)
	eng::u8 planes = 2u;    ///< planos del lienzo (1..6; 0 = inválido)
	eng::u8 background = 0u; ///< índice de color del fondo (del tema)
};

/// Materializa operaciones del modelo sobre una `Surface` recortada a la región (ruta CPU de
/// referencia). Los textos se copian a un buffer local NUL-terminado; `Blit`/`Sprite`/`Palette`
/// se omiten en H1 (el atlas llega en H6 y los sprites en H4). Devuelve cuántas se materializaron.
[[nodiscard]] inline eng::u16 apply_hud_ops(eng::playfield::Surface& surface,
					    eng::Span<const HudDrawOp> ops) noexcept {
	eng::u16 applied = 0u;
	for (eng::usize i = 0u; i < ops.size(); ++i) {
		const HudDrawOp& op = ops[i];
		if (op.box.empty()) {
			continue;
		}
		switch (op.kind) {
		case HudOpKind::Fill:
			if (surface.fill_rect(op.box.x, op.box.y, op.box.w, op.box.h, op.color)) {
				++applied;
			}
			break;
		case HudOpKind::Frame:
			// Marco de 1 px: cuatro rellenos; con menos de 2 px en un eje, un solo relleno.
			if (op.box.w < 2u || op.box.h < 2u) {
				(void)surface.fill_rect(op.box.x, op.box.y, op.box.w, op.box.h, op.color);
			} else {
				(void)surface.fill_rect(op.box.x, op.box.y, op.box.w, 1u, op.color);
				(void)surface.fill_rect(op.box.x, op.box.bottom(), op.box.w, 1u, op.color);
				(void)surface.fill_rect(op.box.x, static_cast<eng::s16>(op.box.y + 1), 1u,
							static_cast<eng::u16>(op.box.h - 2u), op.color);
				(void)surface.fill_rect(op.box.right(), static_cast<eng::s16>(op.box.y + 1), 1u,
							static_cast<eng::u16>(op.box.h - 2u), op.color);
			}
			++applied;
			break;
		case HudOpKind::Text:
		case HudOpKind::Digits: {
			// El texto del op va por valor (buffer fijo); se copia a un buffer local
			// NUL-terminado para `draw_text`/`draw_text_words`.
			char buf[kHudCounterChars] {};
			const eng::usize limit = static_cast<eng::usize>(kHudCounterChars - 1u);
			const eng::usize n = op.text_len < limit ? op.text_len : limit;
			for (eng::usize c = 0u; c < n; ++c) {
				buf[c] = op.text[c];
			}
			// Texto por **palabras** cuando la celda esta alineada a 16 px (2 glifos de
			// Font8 por word): una escritura por fila y plano en vez de un tramo por
			// glifo. Es la ruta barata para contadores sobre fondo ya limpio.
			const bool word_path = (op.box.x & 15) == 0;
			const bool ok = word_path ? surface.draw_text_words(op.box.x, op.box.y, buf, op.color)
						  : surface.draw_text(op.box.x, op.box.y, buf, op.color);
			if (ok) {
				++applied;
			}
			break;
		}
		case HudOpKind::Blit:
		case HudOpKind::Sprite:
		case HudOpKind::Palette:
			break; // H1: sin atlas ni sprites (H4/H6)
		}
	}
	return applied;
}

/// Presentador de franja: **posee el lienzo** (`CanvasPlayfield`), no la memoria. El bloque Chip
/// lo reserva el llamador y debe vivir más que la franja (el compositor lee su vista).
class HudStrip {
public:
	/// Liga el lienzo al bloque Chip ya reservado y valida la configuración. El bloque debe
	/// cubrir `width/8 * planes * height` bytes (lo comprueba `CanvasPlayfield::bind`).
	[[nodiscard]] bool bind(const eng::Block<eng::PlaneTag>& planes,
				const HudStripConfig& cfg) noexcept {
		if (cfg.width == 0u || cfg.height == 0u || cfg.planes == 0u || cfg.planes > 6u) {
			return false;
		}
		playfield::CanvasPlayfield::Config c {};
		c.width = cfg.width;
		c.height = cfg.height;
		c.planes = cfg.planes;
		if (!m_canvas.bind(planes, c)) {
			return false;
		}
		m_canvas.clear(); // la franja nace limpia; el modelo pinta encima
		// **Rellenos del HUD por CPU** (la franja es la ruta CPU de referencia): las
		// operaciones del modelo son rectangulos pequenos/medianos (pips 8x8, deltas de
		// medidor de 2x6, marcos de 1 px) y en un lienzo de 2 planos el arranque del Blitter
		// (~10-14k ciclos por rect, `ATRIBUCION_DE_CICLOS.md` antipatron 3) domina al coste
		// CPU (~100-1000). Con `Auto` el umbral de 64 px manda al Blitter los pips/marcos;
		// con `Cpu` el relleno de la franja completa (clear inicial) tambien va por CPU, que
		// cabe de sobra en el presupuesto del setup. El Blitter queda para las hojas/atlas
		// (H4/H6), que no pasan por `fill_rect`.
		m_canvas.set_raster_policy(playfield::RasterPolicy {
			playfield::AccelMode::Cpu, 0u, true });
		m_cfg = cfg;
		m_ok = true;
		return true;
	}

	/// ¿La franja quedó ligada a un lienzo válido?
	[[nodiscard]] bool ok() const noexcept { return m_ok; }

	/// Configuración vigente.
	[[nodiscard]] const HudStripConfig& config() const noexcept { return m_cfg; }

	/// Rectángulo de la franja en coordenadas de banda (origen 0,0).
	[[nodiscard]] eng::Box bounds() const noexcept {
		return eng::Box {0, 0, m_cfg.width, m_cfg.height};
	}

	/// Superficie recortada a la franja (coordenadas relativas a la banda).
	[[nodiscard]] playfield::Surface surface() noexcept {
		return playfield::Surface {m_canvas,
					   playfield::SurfaceRect {0, 0, m_cfg.width, m_cfg.height}};
	}

	/// Limpia la franja con el color de fondo del tema.
	///
	/// Escribe directamente el lienzo (`CanvasPlayfield::clear`, O(bytes)) en vez de pasar por
	/// `Surface::fill_rect`/`CpuRaster` (coste medido en 227 con `Surface`: ~984k ciclos por un
	/// 640×48×2; el borrado directo es una o dos pasadas de memoria). Es la ruta de setup; para
	/// actualizar valores en caliente usar `HudTextRow` (delta), no `clear()`+`apply()`.
	void clear() noexcept { m_canvas.clear(m_cfg.background); }

	/// Aplica las operaciones del modelo (ruta CPU) y devuelve cuántas se materializaron.
	[[nodiscard]] eng::u16 apply(eng::Span<const HudDrawOp> ops) noexcept {
		playfield::Surface s = surface();
		return apply_hud_ops(s, ops);
	}

	/// Lienzo de la franja (el compositor lee su `hardware_view`).
	[[nodiscard]] const playfield::CanvasPlayfield& canvas() const noexcept { return m_canvas; }

private:
	playfield::CanvasPlayfield m_canvas {};
	HudStripConfig m_cfg {};
	bool m_ok = false;
};

/// **Fila de texto incremental del HUD** (`HudTextRow<MaxChars>`): envuelve
/// `playfield::DiffText<MaxChars>` y fija la posición `(x, y)` y el color de una fila de la
/// franja. `paint(strip, text)` compara con la última cadena pintada y repinta **solo las
/// celdas de 16 px (pares de glifos) que cambiaron** (`Surface::draw_text_words`); si el texto
/// no cambia no escribe nada. Es la forma correcta de actualizar marcadores/contadores en
/// caliente sin llamar a `HudStrip::clear()`/`apply()` completos.
///
/// Contrato (heredado de `DiffText` + `draw_text_words`):
///   - `x` debe ser **múltiplo de 16** (celdas de 2 glifos) y la fila de 8 px debe caber en el
///     clip de la franja (`y >= 0`, `y + 8 <= height`); si no, `paint` devuelve `false` y no
///     avanza el estado (las celdas pendientes se reintentan en la siguiente llamada).
///   - Los bytes se tratan como code points directos ASCII/LATIN-1 (sin decodificar UTF-8).
///   - `MaxChars` debe ser par (estático en `DiffText`); por defecto 64.
///   - El estado del último texto vive en la fila (sin heap); copiar/mover la fila conserva el
///     estado. `reset()` fuerza a repintar todas las celdas en el siguiente `paint`.
///
/// \tparam MaxChars capacidad máxima de la fila en caracteres (par, por defecto 64).
template <eng::u16 MaxChars = 64u>
class HudTextRow {
public:
	/// Fila vacía en (0,0) con color 1; fijar posición/color antes de `paint` (o usar el ctor).
	constexpr HudTextRow() noexcept = default;

	/// Fila en `(x, y)` con `color` (índice de la paleta de la franja).
	/// \param x      coordenada X en píxeles de la banda; **múltiplo de 16**.
	/// \param y      coordenada Y (fila superior de los glifos de 8 px).
	/// \param color  índice de color del tema (0..2^planes-1).
	constexpr HudTextRow(eng::s16 x, eng::s16 y, eng::u8 color) noexcept
		: m_x(x), m_y(y), m_color(color) {}

	/// Pinta `text` en la fila repintando solo las celdas cambiadas.
	/// \param strip  franja ligada (su `Surface` se recorta al lienzo de la banda).
	/// \param text   cadena NUL-terminada (ASCII/LATIN-1); `nullptr` equivale a cadena vacía.
	/// \return `false` si `draw_text_words` rechazó una celda (x sin alinear o fila fuera del
	///         clip); en ese caso el estado no avanza esa celda y se reintenta después.
	[[nodiscard]] bool paint(HudStrip& strip, const char* text) noexcept {
		playfield::Surface s = strip.surface();
		return m_row.paint(s, m_x, m_y, text, m_color);
	}

	/// Olvida la última cadena pintada: la próxima `paint` repinta todas las celdas de la fila.
	void reset() noexcept { m_row.reset(); }

	/// Posición X en píxeles de la banda (múltiplo de 16 para que `paint` no falle).
	[[nodiscard]] constexpr eng::s16 x() const noexcept { return m_x; }
	/// Posición Y en píxeles de la banda (fila superior del glifo).
	[[nodiscard]] constexpr eng::s16 y() const noexcept { return m_y; }
	/// Color lógico de la fila.
	[[nodiscard]] constexpr eng::u8 color() const noexcept { return m_color; }
	/// Reubica la fila (no invalida la caché: el texto es el mismo; mover `x`/`y` exige `reset`).
	void set_position(eng::s16 x, eng::s16 y) noexcept { m_x = x; m_y = y; }
	/// Cambia el color; repintar todo requiere `reset()` (el color no forma parte de la caché).
	void set_color(eng::u8 color) noexcept { m_color = color; }

private:
	playfield::DiffText<MaxChars> m_row {};
	eng::s16 m_x = 0;
	eng::s16 m_y = 0;
	eng::u8 m_color = 1u;
};

} // namespace eng::hud
