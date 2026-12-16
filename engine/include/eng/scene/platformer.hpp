#pragma once

/// \file platformer.hpp
/// **Cuerpo reutilizable de plataformas** (`eng::scene::PlatformerBody`): física
/// de caja 16×16 con salto, gravedad, coyote time y buffer de salto sobre una
/// consulta de sólidos aportada por el juego (`const Solid&` invocable como
/// `bool(s32 x, s32 y, u16 w, u16 h)`), sin conocer tilemaps ni actores.
///
/// El estado es POD de capacidad fija y el paso se resuelve en enteros, sin
/// divisiones ni heap; el llamador consulta `solid` con coordenadas de mundo y
/// decide cómo se dibuja el actor. `DpfWorld`/`Level` solo aportan la cámara y
/// la consulta de colisión; este cuerpo no posee sprites ni memoria.

#include <eng/core/types/types.hpp>

namespace eng::scene {

/// Estado de un cuerpo de plataformas en píxeles de mundo.
struct PlatformerBody {
	eng::s16 x = 0;             ///< borde izquierdo en píxeles de mundo.
	eng::s16 y = 0;             ///< borde superior en píxeles de mundo.
	eng::s16 vy = 0;            ///< velocidad vertical en px/frame (positivo = abajo).
	eng::u16 w = 16u;           ///< ancho de la caja en píxeles (>0).
	eng::u16 h = 16u;           ///< alto de la caja en píxeles (>0).
	bool on_ground = false;     ///< hay sólido bajo la caja en el último paso.
	eng::u8 coyote = 0u;        ///< frames restantes de coyote time (se actualiza solo).
	eng::u8 jump_buffer = 0u;   ///< frames restantes de salto en buffer (se actualiza solo).
};

/// Ajustes del cuerpo de plataformas; todos los valores son px o frames de juego.
struct PlatformerTuning {
	eng::s16 gravity = 1;       ///< aceleración vertical por frame (px/frame²).
	eng::s16 jump_speed = -8;   ///< velocidad inicial del salto (negativa = arriba).
	eng::s16 max_fall = 8;      ///< velocidad vertical máxima hacia abajo (px/frame).
	eng::s16 max_walk = 2;      ///< desplazamiento horizontal máximo por frame (px/frame).
	eng::u8 coyote_frames = 4u; ///< frames de gracia para saltar tras dejar el suelo.
	eng::u8 jump_buffer_frames = 4u; ///< frames que se recuerda una pulsación de salto.
};

/// Resultado de un paso de plataformas (para sonido/animación/estado del juego).
struct PlatformerStepResult {
	bool jumped = false;   ///< el salto se inició en este paso.
	bool landed = false;   ///< el cuerpo tocó suelo bajando en este paso.
	bool hit_wall = false; ///< el desplazamiento horizontal quedó bloqueado.
};

/// Avanza un cuerpo de plataformas un frame de juego.
/// \tparam Solid consulta de sólidos: `bool solid(s32 x, s32 y, u16 w, u16 h)`,
///         debe devolver `true` si la caja en píxeles de mundo `(x,y,w,h)` choca
///         (incluidos los límites del mundo si el juego los trata como sólidos).
/// \param body estado del cuerpo; se modifica x/y/vy/on_ground/coyote/jump_buffer.
/// \param tuning gravedad/salto/límites; se copia solo por lectura.
/// \param move_x desplazamiento horizontal deseado en píxeles; se satura a `±max_walk`.
/// \param jump_pressed `true` solo en el frame en que se pulsa salto (no mantener).
/// \param solid consulta de sólidos, sin ownership; debe sobrevivir a la llamada.
/// \return eventos del paso (`jumped`/`landed`/`hit_wall`).
template <class Solid>
[[nodiscard]] PlatformerStepResult step_platformer(PlatformerBody& body,
						   const PlatformerTuning& tuning,
						   eng::s16 move_x, bool jump_pressed,
						   const Solid& solid) noexcept {
	PlatformerStepResult out {};
	const bool grounded_now = body.vy >= 0 && solid(body.x, body.y + 1, body.w, body.h);
	body.on_ground = grounded_now;
	if (grounded_now) {
		body.coyote = tuning.coyote_frames;
	} else if (body.coyote > 0u) {
		body.coyote -= 1u;
	}
	if (jump_pressed) {
		body.jump_buffer = tuning.jump_buffer_frames;
	}
	if (body.jump_buffer > 0u && (body.on_ground || body.coyote > 0u)) {
		body.vy = tuning.jump_speed;
		body.jump_buffer = 0u;
		body.coyote = 0u;
		body.on_ground = false;
		out.jumped = true;
	} else if (!jump_pressed && body.jump_buffer > 0u) {
		body.jump_buffer -= 1u;
	}
	eng::s16 dx = move_x;
	if (dx > tuning.max_walk) dx = tuning.max_walk;
	if (dx < -tuning.max_walk) dx = -tuning.max_walk;
	if (dx != 0) {
		const eng::s16 nx = body.x + dx;
		if (solid(nx, body.y, body.w, body.h)) {
			out.hit_wall = true;
		} else {
			body.x = nx;
		}
	}
	if (!body.on_ground || body.vy < 0) {
		body.vy += tuning.gravity;
		if (body.vy > tuning.max_fall) body.vy = tuning.max_fall;
	} else {
		body.vy = 0;
	}
	if (body.vy > 0) {
		eng::s16 remaining = body.vy;
		while (remaining > 0) {
			const eng::s16 ny = body.y + 1;
			if (solid(body.x, ny, body.w, body.h)) {
				body.on_ground = true;
				body.vy = 0;
				out.landed = true;
				break;
			}
			body.y = ny;
			--remaining;
		}
	} else if (body.vy < 0) {
		eng::s16 remaining = -body.vy;
		while (remaining > 0) {
			const eng::s16 ny = body.y - 1;
			if (solid(body.x, ny, body.w, body.h)) {
				body.vy = 0;
				break;
			}
			body.y = ny;
			--remaining;
		}
		body.on_ground = false;
	}
	if (body.vy == 0 && body.on_ground) {
		body.on_ground = solid(body.x, body.y + 1, body.w, body.h);
	}
	return out;
}

} // namespace eng::scene
