#pragma once

/// \file draw_target.hpp
/// **Objetivo de dibujo**: agrupa `Surface` + `Rasterizer` + `FramePlan` + clip en un solo
/// valor para que el llamador no junte los tres a mano. Es la puerta única a las
/// primitivas (relleno, línea, texto, blit, chunky→planar) sobre un destino.
///
/// Motivo: antes, dibujar exigía coordinar `Scene::surface()`, el `Rasterizer` del
/// playfield y el `FramePlan`; y `Playfield` tenía que conocer el seam de C2P
/// (`rasterize_c2p`), lo que forzaba a definir un método de `Playfield` en `raster.hpp`
/// (incluye circular). Con `DrawTarget`, el C2P se resuelve contra el `Rasterizer` del
/// playfield y `Playfield` deja de conocer el seam.
///
/// ```cpp
/// eng::graphics::FramePlan plan;
/// auto dt = scene.draw_target(&plan);
/// dt.fill({10, 10, 40, 12}, color);
/// dt.line(0, 0, 319, 0, color);
/// dt.c2p(c2p_request);            // encola en `plan` si el rasterizador es Blitter
/// backend.execute_frame_plan(plan);
/// ```

#include <eng/core/types/box.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/field/raster.hpp>
#include <eng/field/surface.hpp>
#include <eng/graphics/bob.hpp>
#include <eng/graphics/frame_plan.hpp>

namespace eng::playfield {

/// Destino de dibujo: `Surface` + `Rasterizer` + `FramePlan` (opcional) + la geometría
/// del bitmap para los BOBs (`BobTarget`).
class DrawTarget {
public:
	DrawTarget() = default;
	DrawTarget(Surface surface, eng::Ref<Rasterizer> rasterizer,
		   eng::Ref<graphics::FramePlan> plan,
		   graphics::BobTarget bob_target = {}) noexcept
		: m_surface(surface), m_rasterizer(rasterizer), m_plan(plan),
		  m_bob_target(bob_target) {}

	[[nodiscard]] Surface& surface() noexcept { return m_surface; }
	[[nodiscard]] const Surface& surface() const noexcept { return m_surface; }
	[[nodiscard]] eng::Ref<graphics::FramePlan> plan() const noexcept { return m_plan; }
	/// Geometría del bitmap de dibujo para los BOBs (`Sprite::draw`). La prepara el
	/// dueño del destino (p. ej. `Scene::draw_target`); el juego no la construye.
	[[nodiscard]] const graphics::BobTarget& bob_target() const noexcept { return m_bob_target; }
	/// Rasterizador efectivo del destino (el del playfield o el CPU por defecto; nunca nulo).
	[[nodiscard]] eng::NonNull<Rasterizer> rasterizer() const noexcept {
		return m_rasterizer.valid() ? eng::NonNull<Rasterizer>(*m_rasterizer)
					    : eng::NonNull<Rasterizer>(kCpuRaster);
	}
	[[nodiscard]] bool valid() const noexcept { return m_surface.valid(); }

	/// El clip del destino como `Box`.
	[[nodiscard]] eng::Box box() const noexcept { return box_of(m_surface.clip()); }

	// --- Primitivas (delegan en `Surface`, que recorta y enruta CPU/Blitter) ---
	/// \param b  rectángulo; \param color  índice; \param op  operación de rasterizado.
	/// \return `false` si queda fuera del clip.
	bool fill(eng::Box b, eng::u8 color, RasterOp op = RasterOp::Copy) {
		return m_surface.fill_rect(b.x, b.y, b.w, b.h, color, op);
	}
	/// **Tramo horizontal por CPU** (`Copy`): vía barata para muchos tramos cortos (el
	/// materializador de capas indexadas emite uno por run). No pasa por el seam CPU/Blitter.
	/// \return `false` si el tramo queda fuera del clip.
	bool fill_run(eng::Box b, eng::u8 color) {
		return m_surface.fill_span(b.x, b.right(), b.y, color);
	}
	/// \param x0,y0,x1,y1  extremos; \param color  índice; \param op  operación.
	/// \return `false` si la línea queda fuera del clip.
	bool line(eng::s16 x0, eng::s16 y0, eng::s16 x1, eng::s16 y1, eng::u8 color,
		  RasterOp op = RasterOp::Copy) {
		return m_surface.draw_line(x0, y0, x1, y1, color, m_plan, op);
	}
	/// Píxel suelto, recortado al clip del destino.
	/// \param x,y  posición (px); \param color  índice de paleta.
	/// \return `false` si el punto queda fuera del clip.
	bool pixel(eng::s16 x, eng::s16 y, eng::u8 color) {
		return m_surface.set_pixel(x, y, color);
	}
	/// Contorno de círculo (punto medio) recortado al clip; ver `Surface::circle`.
	/// \param cx,cy  centro (px); \param radius  radio (px); \param color  índice.
	/// \return `false` si el contexto no vale o el radio es negativo.
	bool circle(eng::s32 cx, eng::s32 cy, eng::s32 radius, eng::u8 color,
		    RasterOp op = RasterOp::Copy) {
		return m_surface.circle(cx, cy, radius, color, op);
	}
	/// **Texto por palabras** (HUD): delega en `Surface::draw_text_words` (dos glifos de
	/// Font8 por palabra de 16 px, una escritura por fila y plano). `x` debe ir alineada a
	/// 16 px y la fila completa debe caber en el clip.
	bool text_words(eng::s32 x, eng::s32 y, const char* s, eng::u8 color) {
		return m_surface.draw_text_words(x, y, s, color);
	}
	/// Marco de 1 px alrededor de `b` (4 líneas).
	/// \param b  rectángulo; \param color  índice.
	/// \return `false` si no cupo; `true` si siempre había sitio.
	bool frame(eng::Box b, eng::u8 color) {
		const eng::s16 x1 = b.right();
		const eng::s16 y1 = b.bottom();
		// Se dibujan los cuatro lados aunque uno falle; `&` sobre bool disparaba
		// -Wbitwise-instead-of-logical en Clang.
		const bool top = line(b.x, b.y, x1, b.y, color);
		const bool bottom = line(b.x, y1, x1, y1, color);
		const bool left = line(b.x, b.y, b.x, y1, color);
		const bool right = line(x1, b.y, x1, y1, color);
		return top && bottom && left && right;
	}
	/// \param x,y  posición; \param s  cadena; \param color  índice.
	/// \return `false` si no cupo.
	bool text(eng::s16 x, eng::s16 y, const char* s, eng::u8 color) {
		return m_surface.draw_text(x, y, s, color);
	}
	bool blit(graphics::FramePlan& plan, eng::Span<const eng::u16> src, eng::s32 x, eng::s32 y,
		  eng::u16 w, eng::u16 h, eng::u16 src_row_bytes, eng::u32 src_plane_stride,
		  eng::u8 planes, eng::u8 source_shift = 0u, bool descending = false,
		  RasterOp op = RasterOp::Copy) {
		return m_surface.blit(plan, src, x, y, w, h, src_row_bytes, src_plane_stride, planes,
				      source_shift, descending, op);
	}

	/// **Chunky→planar** por el seam: con `plan` encola un `BlitJobKind::C2P`; sin él,
	/// convierte ya con el rasterizador del playfield.
	///
	/// Se usa el rasterizador **Blitter** cuando hay `plan` (el del backend), para que el
	/// `BlitJobKind::C2P` se encole ahí; el `rasterizer()` del playfield suele ser el CPU y
	/// convertiría al instante sin usar el plan (bug: `Scene::c2p` devolvía `true` pero no
	/// llegaba al display). Sin `plan`, o fuera de 4 planos, se cae al CPU del playfield.
	bool c2p(const C2pRequest& req) {
		if (m_plan.valid()) {
			return eng::playfield::kBlitterRaster.c2p(req, m_plan);
		}
		return rasterizer()->c2p(req, {});
	}

private:
	Surface m_surface;
	eng::Ref<Rasterizer> m_rasterizer {};          ///< seam CPU/Blitter (no propietario)
	eng::Ref<graphics::FramePlan> m_plan {};       ///< cola de BlitJobs del frame (no propietaria)
	graphics::BobTarget m_bob_target {};           ///< geometría del bitmap para BOBs
};

} // namespace eng::playfield
