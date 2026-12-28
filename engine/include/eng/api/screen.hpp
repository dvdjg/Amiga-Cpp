#pragma once

/// \file screen.hpp
/// **Contexto de dibujo de alto nivel** (`eng::Screen`) y la racha de blits en streaming
/// (`eng::BlitStream`) que el `App` le inyecta. Es el "RastPort" de la fachada: el juego dibuja
/// sin ver planos, `FramePlan` ni `Rasterizer`, envolviendo un `playfield::DrawTarget`.
///
/// Se separa de `api/game.hpp` (que la reexporta) para que la fachada `App` no acumule el
/// repertorio de primitivas de dibujo en el mismo fichero.

#include <eng/core/types/box.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/draw_target.hpp>
#include <eng/field/playfield.hpp> // `eng::playfield`: nombre público del motor de playfields
#include <eng/graphics/bitmap_view.hpp>
#include <eng/graphics/blitter_state.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/scene/bobs.hpp>

namespace eng {

/// **Racha de blits en streaming**, inyectada por el `App` en el `Screen` de forma *type-erased* (punteros a función + contexto): el `Screen` puede emitir blits inmediatos **sin conocer el backend**. Ver `Screen::stamp`/`clear_now` y `ZERO_COST_FRAME_PATH.md` §Streaming.
/// Los punteros de Blitter viajan como `graphics::BlitPtr` (dirección DMA en Chip): la racha no acepta punteros crudos.
struct BlitStream {
	void* ctx = nullptr; ///< Contexto de la racha; lo posee quien la inyecta (el `App`), el `Screen` solo lo devuelve tal cual.
	bool (*begin)(void*, graphics::BlobOp, u16, u16, s16, s16, s16, s16) = nullptr; ///< Abre la racha con el estado común (`BlobOp`, palabras, alto y módulos).
	void (*one)(void*, graphics::BlitPtr, graphics::BlitPtr, graphics::BlitPtr, u8) = nullptr; ///< Emite un objeto: canales A/B/D y desplazamiento fino (0..15).
	bool (*end)(void*) = nullptr; ///< Cierra la racha (espera al último blit).
	[[nodiscard]] bool valid() const noexcept { return begin != nullptr; }
};

/// **Publicador del frame** inyectado por el `App` en el `Screen` de forma *type-erased*: el
/// juego llama `screen.present()` y el contexto publica el frame con `App::present()` sin que
/// `Screen` conozca el backend. Si el `Screen` no está ligado a escena, `present` no hace nada.
struct Presenter {
	void* ctx = nullptr;          ///< Contexto del publicador (el `App`); lo posee quien lo inyecta.
	void (*fn)(void*) = nullptr;  ///< Thunk que publica el frame; `nullptr` = sin destino.
	/// \return `true` si hay un publicador inyectado.
	[[nodiscard]] bool valid() const noexcept { return fn != nullptr; }
	/// Ejecuta la publicación del frame si hay publicador.
	void run() const noexcept {
		if (fn != nullptr) {
			fn(ctx);
		}
	}
};

/// Declaración adelantada de la capa de actores D (`game_api_types.hpp`): `Screen::bobs`
/// tiene una sobrecarga para ella además de la de `scene::BobLayer`.
class SpriteLayer;

/// **Contexto de dibujo de alto nivel** (análogo al `RastPort`): la app dibuja sin ver planos,
/// `FramePlan` ni `Rasterizer`. Envuelve un `playfield::DrawTarget` (Surface + rasterizador + plan +
/// clip) y ofrece primitivas del dominio.
class Screen {
public:
	Screen() = default;
	explicit constexpr Screen(playfield::DrawTarget target, BlitStream stream = {},
				  Presenter presenter = {}) noexcept
		: m_target(target), m_stream(stream), m_presenter(presenter) {}


	/// \return `true` si la fachada tiene un destino de dibujo válido.
	[[nodiscard]] bool valid() const noexcept { return m_target.valid(); }
	/// \return el rectángulo visible (clip) del contexto de dibujo.
	[[nodiscard]] Box bounds() const noexcept { return m_target.box(); }
	/// **Publica el frame actual** delegando en el publicador que inyectó el `App`
	/// (`App::present()`): ejecuta el trabajo encolado y presenta. No hace nada si el `Screen`
	/// no está ligado a una escena/publicador. Es el verbo de publicación del contrato D.
	void present() const noexcept { m_presenter.run(); }

	/// Borra todo el área de dibujo con `color`.
	/// \param color  índice de paleta (0..2^planos−1).
	void clear(u8 color) {
		const Box b = bounds();
		(void)m_target.fill(b, color);
	}
	/// Rellena `box` con `color` (inmediato, CPU; puede pisar lo dibujado después).
	///
	/// **No restaura el fondo**: es un volcado crudo de color. Para un objeto que se mueve
	/// sobre un fondo estático usa el **sistema de actores** (`World::add_actor` con
	/// `BackgroundPolicy::SaveUnder`), que guarda/restaura el fondo con el Blitter; borrar y
	/// repintar con relleno deja daño permanente en el fondo (medido en la demo 302: el
	/// borrado negro del actor marcaba los bloques estáticos).
	/// \param box    rectángulo a rellenar.
	/// \param color  índice de paleta.
	/// \return `false` si el rectángulo queda fuera del clip.
	bool fill(Box box, u8 color) { return m_target.fill(box, color); }
	/// **Tramo horizontal por CPU** (`Copy`, palabra a palabra): la vía barata cuando se
	/// emiten muchos tramos cortos (materializador de capas indexadas, tiras de HUD), sin el
	/// coste de arranque del Blitter por llamada. `box.h` se ignora (es un run de 1 fila).
	/// \param box    tramo (`x`, `y`, `w`) a rellenar.
	/// \param color  índice de paleta.
	/// \return `false` si queda fuera del clip.
	bool fill_run(Box box, u8 color) { return m_target.fill_run(box, color); }
	/// Dibuja el **marco** de `box` con `color`.
	/// \param box    rectángulo.
	/// \param color  índice de paleta.
	/// \return `false` si queda fuera del clip.
	bool frame(Box box, u8 color) { return m_target.frame(box, color); }
	/// Dibuja una **línea** de `(x0,y0)` a `(x1,y1)`.
	/// \param x0,y0  extremo inicial (px).
	/// \param x1,y1  extremo final (px).
	/// \param color  índice de paleta.
	/// \param op     operación de rasterizado (`Copy`/`Or`/…).
	/// \return `false` si queda fuera del clip.
	bool line(s16 x0, s16 y0, s16 x1, s16 y1, u8 color,
		  playfield::RasterOp op = playfield::RasterOp::Copy) {
		return m_target.line(x0, y0, x1, y1, color, op);
	}
	/// Dibuja el **texto** `s` en `(x, y)`.
	/// \param x,y    posición (px).
	/// \param s      cadena (fuente del engine).
	/// \param color  índice de paleta.
	/// \return `false` si no cabe.
	bool text(s16 x, s16 y, const char* s, u8 color) { return m_target.text(x, y, s, color); }

	/// **Píxel suelto** (`P`), recortado al clip del contexto.
	/// \param x,y    posición (px).
	/// \param color  índice de paleta.
	/// \return `false` si el punto queda fuera del clip.
	bool pixel(s16 x, s16 y, u8 color) { return m_target.pixel(x, y, color); }

	/// **Círculo** (contorno de 1 px) centrado en `(cx, cy)` con radio `radius`, recortado
	/// al clip. El juego pide la figura; el contexto decide cómo escribirla (mapeo del
	/// playfield, CPU/Blitter), igual que `line`/`frame`.
	/// \param cx,cy  centro (px).
	/// \param radius radio en píxeles (>= 0).
	/// \param color  índice de paleta.
	/// \return `false` si el contexto no vale o el radio es negativo.
	bool circle(s32 cx, s32 cy, s32 radius, u8 color,
		    playfield::RasterOp op = playfield::RasterOp::Copy) {
		return m_target.circle(cx, cy, radius, color, op);
	}

	/// **Polígono relleno** (contorno cerrado): rellena el interior de los vértices
	/// `(xs[i], ys[i])` con `color`, recortado al clip del contexto. Usa la ruta de relleno de
	/// polígonos del destino (en Amiga, el `PolygonFillSink` por plano/Blitter cuando está
	/// instalado; si no, scanline CPU); el juego no elige la técnica.
	/// \param xs coordenadas X de los vértices (px), al menos 3 y como máximo 255.
	/// \param ys coordenadas Y de los vértices (px), misma longitud que `xs`.
	/// \param color índice de paleta.
	/// \return `false` si las vistas no coinciden, el número de vértices es inválido o
	///         no hay contexto de dibujo.
	bool fill_polygon(Span<const s16> xs, Span<const s16> ys, u8 color) {
		if (xs.size() != ys.size() || xs.size() < 3u || xs.size() > 255u) {
			return false;
		}
		return m_target.surface().fill_polygon(xs.data(), ys.data(),
						       static_cast<u8>(xs.size()), color);
	}
	/// **Polígono en contorno** (líneas de 1 px entre vértices consecutivos y cierre).
	/// \param xs coordenadas X de los vértices (px), al menos 3 y como máximo 255.
	/// \param ys coordenadas Y de los vértices (px), misma longitud que `xs`.
	/// \param color índice de paleta.
	/// \return `false` si las vistas no coinciden, el número de vértices es inválido o
	///         algún segmento queda fuera del clip.
	bool polygon(Span<const s16> xs, Span<const s16> ys, u8 color) {
		if (xs.size() != ys.size() || xs.size() < 3u || xs.size() > 255u) {
			return false;
		}
		bool ok = true;
		for (usize i = 0u; i < xs.size(); ++i) {
			const usize j = (i + 1u == xs.size()) ? 0u : i + 1u;
			ok = m_target.line(xs[i], ys[i], xs[j], ys[j], color) && ok;
		}
		return ok;
	}

	/// **Texto por palabras** (HUD de depuración): dos glifos de Font8 por palabra de 16 px,
	/// una escritura por fila y plano (`Surface::draw_text_words`). Es la vía barata del
	/// HUD; `x` debe estar alineada a 16 px y la línea (8 filas) dentro del clip.
	/// \param x,y    esquina superior izquierda (x múltiplo de 16).
	/// \param s      texto ASCII/Latin-1 (sin decodificar UTF-8).
	/// \param color  índice de paleta.
	/// \return `false` si la línea no cabe en el clip o `x` no está alineada.
	bool text_words(s32 x, s32 y, const char* s, u8 color) {
		return m_target.text_words(x, y, s, color);
	}

	/// Borra `b` (`D = 0`) **encolado en el plan del frame**, en orden con los sprites (a
	/// diferencia de `fill`, que se vuelca con el rasterizador y puede pisar lo dibujado después).
	/// Es la forma de limpiar una banda/región antes de pintar objetos. `false` si no hay plan.
	bool clear_box(Box b) {
		if (!m_target.plan().valid()) {
			return false;
		}
		return eng::scene::clear_box(*m_target.plan(), m_target.bob_target(), b.x, b.y, b.w, b.h);
	}

	/// **Rellena un rectángulo con un color** (`D = color`) **encolado en el plan** (Blitter), en
	/// orden con los sprites. Es el relleno de color a **coste cero** (a diferencia de `fill`, que
	/// es inmediato y usa el rasterizador/CPU): un `FillRect` **por plano** con cookie-cut
	/// `D = (A & B) | (~A & C)` (`$CA`), donde A = máscara de borde (`AFWM`/`ALWM`), B = color y
	/// C = destino. Los píxeles fuera del rect (primera/última palabra) se **preservan**, así que
	/// `b` puede **no estar alineado a 16 px**. `false` si no hay plan.
	///
	/// **No restaura el fondo** (igual que `fill`): es un relleno de color, no un borrado con
	/// recuperación. Para un objeto que se mueve sobre fondo estático usa el sistema de actores
	/// con `SaveUnder` (restaurar→guardar→dibujar encadenado en el plan).
	/// \param b      rectángulo a rellenar.
	/// \param color  índice de paleta.
	/// \return `false` si no hay plan o el destino no vale.
	bool fill_box(Box b, u8 color) {
		if (!m_target.plan().valid() || b.empty()) {
			return false;
		}
		const graphics::BobTarget t = m_target.bob_target();
		if (t.planes.empty() || t.plane_count == 0u) {
			return false;
		}
		const Box clip = bounds();
		s32 x = b.x;
		s32 y = b.y;
		u16 w = b.w;
		u16 h = b.h;
		if (x < clip.x) {
			const s32 d = clip.x - x;
			if (d >= static_cast<s32>(w)) return true;
			w = static_cast<u16>(w - static_cast<u16>(d));
			x = clip.x;
		}
		if (y < clip.y) {
			const s32 d = clip.y - y;
			if (d >= static_cast<s32>(h)) return true;
			h = static_cast<u16>(h - static_cast<u16>(d));
			y = clip.y;
		}
		const s32 cx1 = static_cast<s32>(clip.x) + clip.w - 1;
		const s32 cy1 = static_cast<s32>(clip.y) + clip.h - 1;
		if (x > cx1 || y > cy1) return true;
		if (x + static_cast<s32>(w) - 1 > cx1) w = static_cast<u16>(cx1 - x + 1);
		if (y + static_cast<s32>(h) - 1 > cy1) h = static_cast<u16>(cy1 - y + 1);
		const u16 wx0 = static_cast<u16>(x & ~15);
		const u16 wx1 = static_cast<u16>((x + static_cast<s32>(w) - 1) & ~15);
		const u16 words = static_cast<u16>(((wx1 - wx0) >> 4) + 1u);
		const u16 afwm = static_cast<u16>(0xffffu >> (x & 15));
		const u16 alwm = static_cast<u16>(0xffffu << (15 - ((x + static_cast<s32>(w) - 1) & 15)));
		const bool inter = (t.layout == graphics::BobLayout::Interleaved);
		const u32 row = t.row_bytes;
		const u32 row_stride = inter ? row * t.plane_count : row;
		const u32 plane_step = t.plane_pointer_step();
		const s16 dmod = eng::graphics::mod16(static_cast<s32>(row_stride) -
						      static_cast<s32>(words) * 2);
		u8* base = t.data() + static_cast<u32>(y) * row_stride + (static_cast<u32>(wx0) >> 3u);
		for (u8 p = 0u; p < t.plane_count; ++p) {
			graphics::BlitJob job {};
			job.destination = graphics::BlitPtr::from_storage(
				reinterpret_cast<u16*>(base + static_cast<u32>(p) * plane_step));
			job.words_per_row = words;
			job.height = h;
			job.bitplane_count = 1u;
			job.destination_modulo_bytes = dmod;
			job.interleaved = true;
			job.minterm = (color & (1u << p)) != 0u ? 0xffu : 0x00u;
			job.fill.afwm = afwm;
			job.fill.alwm = alwm;
			(void)m_target.plan()->add_fill_rect(job);
		}
		return true;
	}

	/// **Dibuja un sprite** (BOB cocinado) en `(x, y)`. La geometría del destino la trae el
	/// contexto de dibujo (`DrawTarget::bob_target`, preparado por la escena), así que el
	/// juego no ve planos, strides ni minterns. `false` si no hay plan de frame o el
	/// sprite/frame no es válido (ver `graphics::Sprite::draw`).
	/// \param spr    sprite cocinado (geometría + frames + máscara).
	/// \param x,y    posición de pantalla del ancla.
	/// \param frame  índice de frame (0 = primero).
	/// \return `false` si no hay plan o el sprite cae fuera del clip.
	bool sprite(const graphics::Sprite& spr, s16 x, s16 y, u8 frame = 0u) {
		if (!m_target.plan().valid()) {
			return false;
		}
		const Box clip = m_target.box();
		// Hoja par interleaved: `spr.width()` es la ventana (2·W: arte + guarda); el arte
		// visible ocupa W = width/2 y el blit ya no toca la guarda salvo 1 palabra con shift.
		const graphics::Bob& bob = spr.bob();
		const u16 art_w = (bob.mask_pack == graphics::BobMaskPack::InterleavedPair &&
				   bob.layout == graphics::BobLayout::Interleaved)
					  ? static_cast<u16>(spr.width() / 2u)
					  : spr.width();
		if (x < clip.x || y < clip.y || static_cast<s32>(x) + art_w >
			static_cast<s32>(clip.x) + clip.w || static_cast<s32>(y) + spr.height() >
			static_cast<s32>(clip.y) + clip.h) return false;
		return spr.draw(*m_target.plan(), m_target.bob_target(), frame, x, y);
	}
	/// **Borra la caja de un sprite** en `(x, y)` (si su política es `ClearRect`).
	bool erase_sprite(const graphics::Sprite& spr, s16 x, s16 y) {
		if (!m_target.plan().valid()) {
			return false;
		}
		return spr.erase(*m_target.plan(), m_target.bob_target(), x, y);
	}

	/// **Dibuja una capa de BOBs** (`scene::BobLayer`) ordenada por su `z`, sin exponer al juego
	/// el `FramePlan` ni el `BobTarget`. Devuelve cuántos actores se dibujaron. `fine_scroll` (px)
	/// compensa el fino del campo (ver `BobLayer::emit`).
	[[nodiscard]] u16 bobs(const scene::BobLayer& layer, u8 fine_scroll = 0u) {
		if (!m_target.plan().valid()) {
			return 0u;
		}
		return layer.emit(*m_target.plan(), m_target.bob_target(), fine_scroll);
	}

	/// **Dibuja una capa de actores de nivel D** (`SpriteLayer` de `game_api_types.hpp`):
	/// recorre sus actores visibles y los pinta con `sprite`. Definida en `game_api_types.hpp`
	/// para que `Screen` no dependa de los tipos D. `fine_scroll` se reserva para el ajuste fino
	/// del campo (no se usa en v0.1). `false`/0 si el `Screen` no está ligado a una escena.
	/// \param layer capa de actores.
	/// \param fine_scroll ajuste fino reservado (px; 0 = sin desplazamiento).
	/// \return número de actores dibujados.
	[[nodiscard]] u16 bobs(const SpriteLayer& layer, u8 fine_scroll = 0u);

	/// **Encola un aviso** (`ticket`) en el plan del frame: se publica como `MsgType::IntentDone`
	/// (con el `ticket` en `payload.user.a`) cuando hayan terminado los trabajos encolados
	/// **hasta ahora** — en modo asíncrono lo dispara la IRQ de fin de blit al cruzar el punto; en
	/// modo síncrono se publica al terminar la cadena (el `present` espera al último blit). Para
	/// avisar al final de la ristra, llamar tras el último `sprite`/`clear_box`/… No consume
	/// Blitter: es una marca en la cadena.
	bool notify(u16 ticket) {
		if (!m_target.plan().valid()) {
			return false;
		}
		return m_target.plan()->add_notify(ticket);
	}

	/// **Blit planar** al plan del frame (copia desde una hoja planar). Para primitivas que
	/// `Screen` no cubre (chunky→planar usa `c2p`). El plan lo pone el contexto.
	bool blit(eng::Span<const u16> src, s32 x, s32 y, u16 w, u16 h, u16 src_row_bytes,
		  u32 src_plane_stride, u8 planes, u8 source_shift = 0u, bool descending = false,
		  playfield::RasterOp op = playfield::RasterOp::Copy) {
		if (!m_target.plan().valid()) {
			return false;
		}
		return m_target.blit(*m_target.plan(), src, x, y, w, h, src_row_bytes, src_plane_stride,
				    planes, source_shift, descending, op);
	}
	/// Copia un asset planar (procedencia Chip + geometría + layout) a la pantalla en el plan del
	/// frame. El juego no pasa punteros, strides ni planos: los trae el asset tipado. `source_x`
	/// (múltiplo de 16 px) y `source_shift` (0..15) permiten copiar una **ventana** con
	/// desplazamiento fino (p. ej. un fondo que scrollea sin re-materializar); el asset debe cubrir
	/// la palabra extra del barrel shift.
	[[nodiscard]] bool bitmap(graphics::ChipBitmapView<PlaneTag> source, Box destination,
				  u16 source_x = 0u, u8 source_shift = 0u, u16 source_y = 0u) {
		const Box screen_bounds = bounds();
		const auto& target = m_target.bob_target();
		if (!m_target.plan().valid() || !source.valid() || destination.empty() ||
		    source.plane_count > graphics::kBlitterMaxPlanes ||
		    source.layout != (target.interleaved() ? graphics::PlaneLayout::Interleaved
						    : graphics::PlaneLayout::Contiguous) ||
		    source.row_bytes < source.width / graphics::kPixelsPerByte ||
		    (source.row_bytes & (graphics::kBytesPerBlitterWord - 1u)) != 0u ||
		    source.planes.size() < source.byte_count() ||
		    destination.x < screen_bounds.x || destination.y < screen_bounds.y ||
		    source_shift >= 16u ||
		    (source_x & (graphics::kPixelsPerBlitterWord - 1u)) != 0u ||
		    static_cast<s32>(destination.x) + destination.w > static_cast<s32>(screen_bounds.x) + screen_bounds.w ||
		    static_cast<s32>(destination.y) + destination.h > static_cast<s32>(screen_bounds.y) + screen_bounds.h ||
		    (destination.x & (graphics::kPixelsPerBlitterWord - 1u)) != 0 ||
		    (destination.w & (graphics::kPixelsPerBlitterWord - 1u)) != 0u ||
		    source.width / graphics::kPixelsPerBlitterWord > graphics::kBlitterMaxWordsPerRow ||
		    source.height > graphics::kBlitterMaxRows ||
		    destination.h > source.height ||
		    static_cast<u32>(source_y) + destination.h > source.height) return false;
		const u16 words = static_cast<u16>(destination.w / graphics::kPixelsPerBlitterWord);
		const u32 copied_row_bytes = static_cast<u32>(words) * graphics::kBytesPerBlitterWord;
		const u32 source_byte_x = static_cast<u32>(source_x) / graphics::kPixelsPerByte;
		// La ventana + la palabra extra del barrel shift deben caber en la fila del asset.
		if (source_byte_x + copied_row_bytes +
			    (source_shift != 0u ? graphics::kBytesPerBlitterWord : 0u) >
		    source.row_bytes) {
			return false;
		}
		const u32 source_row_stride = source.interleaved()
				       ? static_cast<u32>(source.row_bytes) * source.plane_count
				       : source.row_bytes;
		const bool source_interleaved = source.interleaved();
		const bool destination_interleaved = target.interleaved();
		if (source.plane_count != target.plane_count || source_interleaved != destination_interleaved)
			return false;
		const u32 destination_row_stride = target.interleaved()
					   ? static_cast<u32>(target.row_bytes) * target.plane_count
					   : target.row_bytes;
		graphics::BlitJob job {};
		job.kind = graphics::BlitJobKind::CopyRect;
		job.source = graphics::BlitPtr {source.planes,
						static_cast<s32>(source_byte_x +
								 static_cast<u32>(source_y) * source_row_stride)};
		job.destination = graphics::BlitPtr {target.planes,
			static_cast<s32>(static_cast<u32>(destination.y) * destination_row_stride +
					 destination.x / graphics::kPixelsPerByte)};
		job.words_per_row = words;
		job.source_shift = source_shift;
		const u32 max_rows = static_cast<u32>(graphics::kBlitterMaxRows);
		const u32 flat_rows = static_cast<u32>(destination.h) * source.plane_count;
		if (source_interleaved && destination_interleaved && destination.h < source.height && flat_rows <= max_rows) {
			// Interleaved a interleaved: un solo blit encadena los planos de cada fila fisica.
			job.height = static_cast<u16>(flat_rows);
			job.source_modulo_bytes = static_cast<s16>(source.row_bytes - copied_row_bytes);
			job.destination_modulo_bytes = static_cast<s16>(target.row_bytes - copied_row_bytes);
			job.bitplane_count = 1u;
			job.interleaved = true;
			job.source_plane_stride_bytes = 0u;
			job.destination_plane_stride_bytes = 0u;
		} else {
			job.height = destination.h;
			job.source_modulo_bytes = static_cast<s16>(source_row_stride - copied_row_bytes);
			job.destination_modulo_bytes = static_cast<s16>(destination_row_stride - copied_row_bytes);
			job.bitplane_count = source.plane_count;
			job.interleaved = source_interleaved;
			job.source_plane_stride_bytes = source.plane_pointer_step();
			job.destination_plane_stride_bytes = target.plane_pointer_step();
		}
		return m_target.plan()->add_copy_rect(job);
	}

	/// **Chunky→planar** por el seam (Blitter si hay plan, si no CPU del playfield).
	bool c2p(const playfield::C2pRequest& req) { return m_target.c2p(req); }

	/// El objetivo de dibujo subyacente (para efectos avanzados; el juego normal no lo necesita).
	[[nodiscard]] playfield::DrawTarget& target() noexcept { return m_target; }

	/// **Racha de estampado (streaming)**: emite copias de `sheet` al Blitter **en el momento** de
	/// cada `at()` (espera al blit anterior y escribe solo los registros que cambian), **sin
	/// `FramePlan` ni pasada de ejecución**. El juego describe objetos; el motor emite. Ver
	/// `ZERO_COST_FRAME_PATH.md` §Streaming. Requiere dibujar en orden con `clear_now` (no mezclar
	/// con el plan, que se ejecuta en `present`).
	struct StampRun {
		BlitStream stream {};
		const graphics::Sprite* sheet = nullptr;
		graphics::BobTarget target {};
		graphics::BlobOp op = graphics::BlobOp::CookieCut;
		u16 words = 0u;
		s32 start_row = 0;
		/// Posición máxima admitida para el ancla, precalculada al abrir la racha con el
		/// tamaño del sprite (`destino - sprite`). El chequeo por objeto son dos comparaciones
		/// sin signo (una sola bifurcación con OR bit a bit): un `x`/`y` negativo envuelve y se
		/// rechaza. `max_y = 0x7fff` = altura desconocida (destino de banda).
		u16 max_x = 0u;
		u16 max_y = 0x7fffu;
		bool active = false;

		/// Emite una copia del `frame` del sprite en `(x, y)`.
		/// El Blitter **no recorta**: si el sprite no cabe entero en el destino (por
		/// cualquiera de los cuatro lados), no se emite (evita escribir fuera de la reserva
		/// del bitmap). El juego decide si mueve o recorta antes de pedirlo.
		ENG_ALWAYS_INLINE inline bool at(s16 x, s16 y, u8 frame) {
			if (!active || sheet == nullptr) {
				return false;
			}
			const graphics::Bob& bob = sheet->bob();
			if (frame >= bob.frame_count) {
				return false;
			}
			// El Blitter no recorta: si no cabe entero no se emite. OR bit a bit (sin
			// cortocircuito): dos comparaciones y un solo salto.
			if ((static_cast<u16>(x) > max_x) | (static_cast<u16>(y) > max_y)) {
				return false;
			}
			const s16 wx = static_cast<s16>(x & ~15);
			// Origen: la hoja es un `ChipView<BobTag>`, así que `BlitPtr` sale de ella directamente (sin punteros crudos).
			// Sin `__mulsi3`: `frame` y `y` son de 16 bits (`mulu.w`), no hace falta el producto de 32.
			const eng::s32 frame_off = static_cast<eng::s32>(
				eng::math::mulu32x16(bob.frame_stride, static_cast<eng::u16>(frame)));
			const graphics::BlitPtr image = graphics::BlitPtr {bob.sheet, frame_off};
			const graphics::BlitPtr image_word1 = graphics::BlitPtr {bob.sheet, frame_off + static_cast<eng::s32>(words) * 2};
			// Destino: plano 0 de la fila `y` de la rejilla de BOBs (interleaved), palabra `wx/16`.
			const eng::u32 row_off = eng::math::mulu16(
				static_cast<eng::u16>(start_row), static_cast<eng::u16>(y));
			const graphics::BlitPtr dst = graphics::BlitPtr {target.plane_address(
				0u, static_cast<eng::s32>(row_off + (static_cast<eng::u32>(wx) >> 3u)))};
			if (op == graphics::BlobOp::CookieCut) {
				stream.one(stream.ctx, image_word1, image, dst, static_cast<u8>(x & 15));
			} else {
				stream.one(stream.ctx, image, image, dst, static_cast<u8>(x & 15));
			}
			return true;
		}
		/// Espera al último blit de la racha.
		bool done() {
			if (!active) {
				return false;
			}
			active = false;
			return stream.end(stream.ctx);
		}
	};

	/// Abre una racha de estampado; el `BlobOp` sale de la política del sprite (`Or`, `Opaque` o
	/// `CookieCut`). `false`/inactivo si el backend no la soporta o el sprite no vale.
	[[nodiscard]] StampRun stamp(const graphics::Sprite& sheet) {
		StampRun run {};
		if (!m_stream.valid() || !sheet.valid()) {
			return run;
		}
		const graphics::BobTarget bt = m_target.bob_target();
		const graphics::Bob& bob = sheet.bob();
		if (bob.sheet.empty() || bt.planes.empty() || bob.width < 16u) {
			return run;
		}
		const u16 words = static_cast<u16>(bob.width / 16u);
		const s16 amod = static_cast<s16>(words * 2u);
		const s16 dmod = static_cast<s16>(static_cast<s32>(bt.row_bytes) - static_cast<s32>(words) * 2);
		const u16 height = static_cast<u16>(bob.height * bob.planes);
		graphics::BlobOp op = graphics::BlobOp::CookieCut;
		if (bob.draw == graphics::BobDraw::Or) {
			op = graphics::BlobOp::Or;
		} else if (bob.draw == graphics::BobDraw::Opaque) {
			op = graphics::BlobOp::Opaque;
		}
		if (!m_stream.begin(m_stream.ctx, op, words, height, amod, amod, dmod, dmod)) {
			return run;
		}
		run.stream = m_stream;
		run.sheet = &sheet;
		run.target = bt;
		run.op = op;
		run.words = words;
		run.start_row = static_cast<s32>(bt.row_bytes) * bt.plane_count;
		const u32 width_limit = bt.width != 0u ? bt.width
						      : static_cast<u32>(bt.row_bytes) * 8u;
		const u16 max_x =
			width_limit >= bob.width ? static_cast<u16>(width_limit - bob.width) : 0u;
		run.max_x = max_x;
		run.max_y = (bt.height != 0u && bt.height >= bob.height)
				    ? static_cast<u16>(bt.height - bob.height)
				    : 0x7fffu;
		run.active = true;
		return run;
	}

	/// **Borra ahora** (streaming, `D = 0`) el rectángulo `box` (palabras completas de todos los
	/// planos, interleaved). Complementa a `stamp`; ambas emiten **en orden**, sin `FramePlan`.
	/// `box.x` debe estar **alineado a 16 px** (el blit D-only de la racha no lleva máscaras
	/// de borde): un valor no alineado se rechaza en vez de borrar palabras de más. El
	/// rectángulo debe caber entero en el destino; si no, `false` (el Blitter no recorta).
	bool clear_now(Box box) {
		if (!m_stream.valid() || box.empty() || box.x < 0 || (box.x & 15) != 0) {
			return false;
		}
		const graphics::BobTarget bt = m_target.bob_target();
		if (bt.planes.empty() || bt.row_bytes == 0u) {
			return false;
		}
		if (static_cast<u32>(box.x) + box.w > bt.width ||
		    static_cast<u32>(box.y) + box.h > bt.height) {
			return false;
		}
		const u16 words = static_cast<u16>((box.w + 15u) / 16u);
		if (words == 0u || static_cast<u32>(box.x >> 3) + static_cast<u32>(words) * 2u > bt.row_bytes) {
			return false;
		}
		const u16 height = static_cast<u16>(box.h * bt.plane_count);
		const u32 row_stride = static_cast<u32>(bt.row_bytes) * bt.plane_count;
		// Fila completa de un plano → filas interleaved contiguas: un solo blit D-only, `dmod = 0`.
		const bool full_row = (static_cast<u32>(words) * 2u == bt.row_bytes);
		const s16 dmod = full_row ? 0
					  : static_cast<s16>(static_cast<s32>(row_stride) -
								     static_cast<s32>(words) * 2);
		// Destino: plano 0 de la fila `box.y`, palabra `box.x/16` (la vista del destino ya
		// es Chip: la dirección DMA sale de ella sin cast).
		const graphics::BlitPtr dst = graphics::BlitPtr {bt.plane_address(
			0u, static_cast<eng::s32>(static_cast<u32>(box.y) * row_stride + (static_cast<u32>(box.x) >> 3u)))};
		if (!m_stream.begin(m_stream.ctx, graphics::BlobOp::Clear, words, height, 0, 0, 0, dmod)) {
			return false;
		}
		m_stream.one(m_stream.ctx, graphics::BlitPtr {}, graphics::BlitPtr {}, dst, 0u);
		return m_stream.end(m_stream.ctx);
	}

	/// **Copia un rect ahora** (streaming, `D = C`): `words`×`height` palabras de `src` a `dst` con módulos `cmod`/`dmod` (bytes). Para desplazar/copiar una banda fuera del plan (scroll). `src`/`dst` son direcciones DMA en Chip (`graphics::BlitPtr`).
	bool copy_now(graphics::BlitPtr src, graphics::BlitPtr dst, u16 words, u16 height, s16 cmod, s16 dmod) {
		if (!m_stream.valid() || !src.addr.valid() || !dst.addr.valid() || words == 0u || height == 0u) {
			return false;
		}
		if (!m_stream.begin(m_stream.ctx, graphics::BlobOp::Copy, words, height, 0, 0, cmod, dmod)) {
			return false;
		}
		m_stream.one(m_stream.ctx, src, graphics::BlitPtr {}, dst, 0u);
		return m_stream.end(m_stream.ctx);
	}

private:
	playfield::DrawTarget m_target;
	BlitStream m_stream {};
	Presenter m_presenter {}; ///< publicador del frame inyectado por el `App` (opcional).
};

} // namespace eng
