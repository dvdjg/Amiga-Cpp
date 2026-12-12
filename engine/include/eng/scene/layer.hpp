#pragma once

/// \file layer.hpp
/// **Capa de dibujo** (`eng::scene::DrawLayer`): la **política de capa** — los objetos se describen
/// en el **setup** con una forma estática (tipo/geometría/color) y una **posición dinámica** que el
/// juego actualiza por frame. `emit` vuelca la capa a una cola de intención
/// (`graphics::IntentQueue`).
///
/// Separación de responsabilidades: la **cola** y el **vocabulario** (`DrawIntent`) son el
/// **mecanismo** (`eng::graphics`); la **capa** (qué dibuja cada objeto y qué cambia por frame) es
/// **política de escena**, y vive aquí. No es una cola: es una **receta de capa**.
/// Ver `docs/engine/architecture/INTENT_PLANNER.md` §9.

#include <eng/core/types/types.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/field/draw_target.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/intent_queue.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/os/intent_done.hpp>

namespace eng::scene {

using eng::graphics::DrawIntent;

/// **Ejecutor de la intención de dibujo** hacia el plan del frame: compila un `DrawIntent` de tipo
/// `Sprite` con `Sprite::draw` (el plan decide CPU/Blitter). Es el puente **intención → `FramePlan`**
/// (el sumidero), apto como `Executor` de una `IntentQueue` (`ready`/`run`).
///
/// Recuerda el **rectángulo previo por objeto** (`DrawIntent::id`) para el borrado por caja y el
/// **save-under** (`BobErase::RestoreUnder`): restaura la caja previa, guarda la nueva y dibuja.
/// El buffer de guardado (opcional) se liga en el constructor; sin él, `RestoreUnder` se rechaza.
class SpritePlanExecutor {
public:
	/// Máximo de objetos con estado previo (slot de `DrawIntent::id`).
	static constexpr eng::u8 kMaxObjects = 16u;

	constexpr SpritePlanExecutor() noexcept = default;

	/// Liga el plan (el sumidero), la geometría de destino y, opcionalmente, el buffer del
	/// save-under (`save_words_per_row`/`save_height` = su capacidad; vacío = sin save-under).
	/// No propietario; los buffers deben vivir más que el ejecutor.
	constexpr SpritePlanExecutor(eng::graphics::FramePlan& plan,
				     const eng::graphics::BobTarget& target,
				     eng::ChipView<eng::BobTag> save = {},
				     eng::u16 save_words_per_row = 0u,
				     eng::u16 save_height = 0u) noexcept {
		bind(plan, target, save, save_words_per_row, save_height);
	}

	/// Liga/religa el plan, el destino y el buffer de guardado (p. ej. tras reservar memoria).
	constexpr void bind(eng::graphics::FramePlan& plan, const eng::graphics::BobTarget& target,
			    eng::ChipView<eng::BobTag> save = {}, eng::u16 save_words_per_row = 0u,
			    eng::u16 save_height = 0u) noexcept {
		m_plan = plan;
		m_target = target;
		m_save = save;
		m_save_words_per_row = save_words_per_row;
		m_save_height = save_height;
	}

	/// Liga el `copper::Plan` (opcional) para volcar las **necesidades de copper** de cada
	/// intención, ancladas a la Y del objeto. `display_top` es la primera línea del display.
	constexpr void bind_copper(eng::copper::Plan& plan, eng::s16 display_top) noexcept {
		m_copper = plan;
		m_display_top = display_top;
	}

	/// Liga el **destino de dibujo** para las intenciones `Rect`/`Line`/`Text` (primitivas inmediatas
	/// sobre el `DrawTarget`, con su clip y rasterizador). Sin él, esas intenciones se consumen
	/// sin dibujar; los sprites siguen usando `m_target`.
	constexpr void bind_draw_target(eng::playfield::DrawTarget& draw) noexcept { m_draw = draw; }

	/// ¿Puede ejecutar ya? Requiere el plan del frame y al menos una geometría de destino
	/// (BOBs o `DrawTarget`).
	[[nodiscard]] constexpr bool ready() const noexcept {
		return m_plan.valid() && (m_target.valid() || m_draw.valid());
	}

	/// Compila una intención al plan o al `DrawTarget`; devuelve `false` **solo** si la vía pide
	/// reintento (plan/destino aún no disponible). Una primitiva recortada o un sprite fuera de
	/// pantalla se considera **consumida** (no bloquea la cola).
	///
	/// La **política** viaja en la intención: `erase` (fondo) restaura/borra la caja previa y `draw`
	/// (transparencia) elige el minterm; el asset solo aporta la hoja/geometría.
	bool run(const DrawIntent& item) noexcept {
		if (!m_plan.valid()) {
			return false;
		}
		if (item.kind == eng::graphics::DrawKind::Rect) {
			if (m_draw.valid()) {
				(void)m_draw->fill(eng::Box {item.x, item.y, item.w, item.h}, item.color);
			}
			return true; // recortada o sin destino: consumida, no reintento
		}
		if (item.kind == eng::graphics::DrawKind::Line) {
			if (m_draw.valid()) {
				(void)m_draw->line(item.x, item.y, item.x2, item.y2, item.color);
			}
			return true;
		}
		if (item.kind == eng::graphics::DrawKind::Text) {
			if (m_draw.valid() && item.text != nullptr) {
				(void)m_draw->text(item.x, item.y, item.text, item.color);
			}
			return true;
		}
		if (item.kind != eng::graphics::DrawKind::Sprite) {
			return true; // vocabulario futuro: consumido sin efecto
		}
		if (!item.sheet.valid()) {
			return true; // sprite inválido: consumido, no bloquea
		}
		if (!m_target.valid()) {
			return false; // falta geometría de destino: reintento cuando el host la ligue
		}
		eng::graphics::Bob bob = item.sheet->bob();
		bob.draw = item.draw;
		bob.erase = item.erase;
		const bool track = item.id < kMaxObjects;
		const eng::graphics::DirtyRect cur {
			item.x, item.y, static_cast<eng::s16>(item.x + static_cast<eng::s16>(bob.width)),
			static_cast<eng::s16>(item.y + static_cast<eng::s16>(bob.height))};
		if (track && item.erase == eng::graphics::BobErase::RestoreUnder) {
			const eng::graphics::DirtyRect prev = m_prev[item.id];
			if (prev.valid() &&
			    !eng::graphics::bob_restore_box(*m_plan, bob, prev.width(), prev.height(),
							    prev.left, prev.top, *m_target, m_save,
							    m_save_words_per_row, m_save_height)) {
				return true; // recurso insuficiente: consumido
			}
			if (!eng::graphics::bob_save_box(*m_plan, bob, cur.width(), cur.height(), cur.left,
							 cur.top, *m_target, m_save, m_save_words_per_row,
							 m_save_height)) {
				return true;
			}
			m_prev[item.id] = cur;
		} else if (track && item.erase == eng::graphics::BobErase::ClearRect) {
			const eng::graphics::DirtyRect prev = m_prev[item.id];
			if (prev.valid() &&
			    !eng::graphics::bob_erase_box(*m_plan, bob, prev.width(), prev.height(), prev.left,
							  prev.top, *m_target)) {
				return true;
			}
			m_prev[item.id] = cur;
		}
		// Necesidades de copper del objeto, ancladas a su Y (si hay plan de copper ligado).
		if (m_copper.valid() && !item.copper.empty()) {
			m_copper->add_anchored(item.copper.data(), item.copper.size(),
					       static_cast<eng::s32>(m_display_top) + item.y, 0u,
					       static_cast<eng::u8>(item.id));
		}
		(void)eng::graphics::bob_draw(*m_plan, bob, item.frame, item.x, item.y, *m_target);
		return true; // recortado/fuera: consumido
	}

private:
	eng::Ref<eng::graphics::FramePlan> m_plan {};
	eng::Ref<const eng::graphics::BobTarget> m_target {};
	eng::ChipView<eng::BobTag> m_save {};
	eng::u16 m_save_words_per_row = 0u;
	eng::u16 m_save_height = 0u;
	eng::Ref<eng::copper::Plan> m_copper {};
	eng::Ref<eng::playfield::DrawTarget> m_draw {};
	eng::s16 m_display_top = 0;
	eng::graphics::DirtyRect m_prev[kMaxObjects] {};
};

/// **Capa de dibujo**: objetos descritos **en el setup** (forma invariante) con una posición
/// **dinámica** por frame. `emit` recorre y encola con el dato del frame — **solo lo dinámico**
/// cambia (regla de coste): sin reconstruir, sin asignar.
/// \tparam N capacidad o dimensión fija
template <eng::u16 N>
class DrawLayer {
public:
	[[nodiscard]] constexpr eng::u16 count() const noexcept { return m_count; }

	/// Alta de un objeto (setup): la **forma** base (kind/geometría/color; `x`/`y` se ignoran) y su
	/// posición inicial.
	constexpr bool add(const DrawIntent& shape, eng::s16 x, eng::s16 y) noexcept {
		if (m_count >= N) {
			return false;
		}
		m_shape[m_count] = shape;
		m_x[m_count] = x;
		m_y[m_count] = y;
		++m_count;
		return true;
	}

	/// **Frame**: mueve un objeto (solo el dato dinámico).
	constexpr void move(eng::u16 i, eng::s16 x, eng::s16 y) noexcept {
		m_x[i] = x;
		m_y[i] = y;
	}

	/// **Frame**: reproduce la capa en la cola con las posiciones actuales (recorrido mínimo).
	/// \tparam Queue tipo de cola de trabajos
	/// \return número de intenciones encoladas; si la cola se llena, se detiene (sin bloquear) y
	///         el resto queda para el frame siguiente.
	template <class Queue>
	[[nodiscard]] eng::u16 emit(Queue& queue) const noexcept {
		eng::u16 n = 0u;
		for (eng::u16 i = 0u; i < m_count; ++i) {
			DrawIntent d = m_shape[i];
			d.x = m_x[i];
			d.y = m_y[i];
			d.id = static_cast<eng::u8>(i); // slot para el estado previo del ejecutor
			if (queue.enqueue(d) == eng::kInvalidTicket) {
				break;
			}
			++n;
		}
		return n;
	}

private:
	DrawIntent m_shape[N] {};
	eng::s16 m_x[N] {};
	eng::s16 m_y[N] {};
	eng::u16 m_count = 0u;
};

/// **Planner de dibujo** de la capa A: une la **cola de intención** (`DrawQueue`), la **vía**
/// (`SpritePlanExecutor` → `FramePlan`/`DrawTarget`) y la **completación** (`IntentDonePoster` →
/// `Msg`) en un objeto, como `audio::SoundPlanner` hace con el plan de audio. El juego declara
/// sin bloquear y drena en el bucle; no ve `BlitJob`/registros.
///
/// \tparam N     capacidad de la cola (potencia de dos; capacidad útil `N-1`).
/// \tparam PortN capacidad del puerto de completaciones.
template <eng::u16 N = 16u, eng::u16 PortN = 32u>
class DrawPlanner : public eng::util::Noncopyable {
	static_assert((N & (N - 1u)) == 0u, "DrawPlanner: N potencia de dos");

public:
	/// Planner vacío; ligar con `bind` antes de usar (útil para un miembro persistente).
	DrawPlanner() noexcept = default;

	/// Liga el plan del frame, la geometría de destino de los BOBs y el puerto de eventos.
	/// No propietario: plan, target y puerto deben vivir más que el planner.
	DrawPlanner(eng::graphics::FramePlan& plan, const eng::graphics::BobTarget& target,
		    eng::os::MsgPort<PortN>& port, eng::ChipView<eng::BobTag> save = {},
		    eng::u16 save_words_per_row = 0u, eng::u16 save_height = 0u) noexcept {
		bind(plan, target, port, save, save_words_per_row, save_height);
	}

	/// Liga/religa el plan, la geometría de destino y el puerto (tras reservar memoria).
	/// \param plan  plan del frame (sumidero de los sprites).
	/// \param target geometría Chip del destino de los BOBs.
	/// \param port  puerto de completaciones `IntentDone`.
	/// \param save  buffer de save-under (opcional; vacío = sin save-under).
	/// \param save_words_per_row palabras por fila del buffer de save-under.
	/// \param save_height filas del buffer de save-under.
	void bind(eng::graphics::FramePlan& plan, const eng::graphics::BobTarget& target,
		  eng::os::MsgPort<PortN>& port, eng::ChipView<eng::BobTag> save = {},
		  eng::u16 save_words_per_row = 0u, eng::u16 save_height = 0u) noexcept {
		m_exec.bind(plan, target, save, save_words_per_row, save_height);
		m_queue.bind(m_exec);
		m_queue.bind_done(eng::os::IntentDonePoster<PortN> {&port});
	}

	/// Liga el `DrawTarget` para las intenciones `Rect`/`Line`.
	void bind_draw_target(eng::playfield::DrawTarget& draw) noexcept { m_exec.bind_draw_target(draw); }
	/// Liga el plan de Copper opcional para las necesidades ancladas de los actores.
	void bind_copper(eng::copper::Plan& plan, eng::s16 display_top) noexcept {
		m_exec.bind_copper(plan, display_top);
	}

	/// Declara una intención sin esperar; `eng::kInvalidTicket` si la cola está llena.
	[[nodiscard]] Ticket declare(const DrawIntent& item) noexcept { return m_queue.enqueue(item); }

	/// Reproduce una capa/receta en la cola; devuelve cuántas intenciones entraron.
	/// \tparam Layer tipo con `emit(Queue&)` (p. ej. `DrawLayer`/`DrawRecipe`).
	template <class Layer>
	[[nodiscard]] eng::u16 emit(const Layer& layer) noexcept {
		return layer.emit(m_queue);
	}

	/// Drena la cola al plan/destino (no bloquea) y postea `IntentDone` por petición ejecutada.
	void flush() noexcept { m_queue.flush(); }
	/// Espera explícita a que la cola se vacíe (como `glFinish`; no usar en el bucle normal).
	void wait_all() noexcept { m_queue.wait_all(); }

	[[nodiscard]] bool empty() const noexcept { return m_queue.empty(); }
	[[nodiscard]] eng::u16 pending() const noexcept { return m_queue.pending(); }
	[[nodiscard]] SpritePlanExecutor& executor() noexcept { return m_exec; }
	[[nodiscard]] const SpritePlanExecutor& executor() const noexcept { return m_exec; }

private:
	SpritePlanExecutor m_exec {};
	eng::graphics::DrawQueue<N, SpritePlanExecutor, eng::os::IntentDonePoster<PortN>> m_queue {};
};

} // namespace eng::scene
