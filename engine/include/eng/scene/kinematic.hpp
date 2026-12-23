#pragma once

/// \file kinematic.hpp
/// **Cuerpo cinemático 2D reutilizable** (`eng::scene::KinematicBody`): caja en
/// coordenadas de mundo con velocidad y movimiento resuelto por ejes contra una
/// consulta de sólidos del juego. No conoce gravedad, salto, género ni motor de
/// mapa: plataformas, shooters, acción, puzzles o RPG lo configuran con su
/// propia velocidad y política.
///
/// ```cpp
/// eng::scene::KinematicBody body {.x = 40, .y = 48};
/// body.vx = move_x;
/// body.vy += gravity;
/// const auto r = eng::scene::move_kinematic(body, solid);
/// if (eng::scene::has_contact(body.contacts, eng::scene::contact_down)) { ... }
/// ```
///
/// La consulta `solid` es `bool(s32 x, s32 y, u16 w, u16 h)` y devuelve `true`
/// si la caja choca en píxeles de mundo. El movimiento es por píxel (sin
/// atravesar sólidos a velocidades normales de juego), sin heap ni registros.

#include <eng/core/types/types.hpp>

namespace eng::scene {

/// Bits de contacto de `KinematicBody::contacts`.
inline constexpr eng::u8 contact_left = 1u << 0u;
inline constexpr eng::u8 contact_right = 1u << 1u;
inline constexpr eng::u8 contact_up = 1u << 2u;
inline constexpr eng::u8 contact_down = 1u << 3u;

/// Estado de una caja cinemática en píxeles de mundo.
struct KinematicBody {
	eng::s16 x = 0;        ///< borde izquierdo en píxeles de mundo.
	eng::s16 y = 0;        ///< borde superior en píxeles de mundo.
	eng::s16 vx = 0;       ///< velocidad X en px/frame; se anula al chocar en X.
	eng::s16 vy = 0;       ///< velocidad Y en px/frame; se anula al chocar en Y.
	eng::u16 w = 16u;      ///< ancho de la caja en píxeles (>0).
	eng::u16 h = 16u;      ///< alto de la caja en píxeles (>0).
	eng::u8 contacts = 0u; ///< bits `contact_*` tras `move_kinematic`.
};

/// Resultado del último `move_kinematic`: desplazamiento real y contactos.
struct KinematicMoveResult {
	eng::s16 moved_x = 0;  ///< píxeles movidos en X en este paso (con signo).
	eng::s16 moved_y = 0;  ///< píxeles movidos en Y en este paso (con signo).
	eng::u8 contacts = 0u; ///< bits `contact_*` sondeados al final del paso.
};

/// Comprueba si `contacts` contiene el bit de contacto indicado.
/// \param contacts máscara `contact_*` de `KinematicBody::contacts`.
/// \param bit bit `contact_*` a consultar.
/// \return `true` si el contacto está activo.
[[nodiscard]] constexpr bool has_contact(eng::u8 contacts, eng::u8 bit) noexcept {
	return (contacts & bit) != 0u;
}

/// Mueve un cuerpo cinemático por ejes (X y después Y) contra `solid_x`/`solid_y`.
/// \tparam SolidX consulta `bool(s32 x, s32 y, u16 w, u16 h)`: `true` si la caja choca en el
///         eje X (sólidos, límite de mundo…).
/// \tparam SolidY consulta `bool(s32 x, s32 y, u16 w, u16 h, s16 old_y)`: `true` si bloquea el
///         movimiento en el eje Y (incluye one-way con `old_y`).
/// \param body estado del cuerpo; actualiza x/y y anula vx/vy al chocar.
/// \param solid_x consulta de sólidos X, sin ownership; debe sobrevivir a la llamada.
/// \param solid_y consulta de sólidos Y, sin ownership; debe sobrevivir a la llamada.
/// \return desplazamiento real y contactos `Left/Right/Up/Down` del cuerpo.
template <class SolidX, class SolidY>
[[nodiscard]] KinematicMoveResult move_kinematic_axes(KinematicBody& body, const SolidX& solid_x,
						      const SolidY& solid_y) noexcept {
	KinematicMoveResult out {};
	eng::u8 contacts = 0u;
	if (body.vx > 0) {
		eng::s16 remaining = body.vx;
		while (remaining > 0) {
			const eng::s16 nx = body.x + 1;
			if (solid_x(nx, body.y, body.w, body.h)) {
				contacts |= contact_right;
				body.vx = 0;
				break;
			}
			body.x = nx;
			++out.moved_x;
			--remaining;
		}
	} else if (body.vx < 0) {
		eng::s16 remaining = body.vx;
		while (remaining < 0) {
			const eng::s16 nx = body.x - 1;
			if (solid_x(nx, body.y, body.w, body.h)) {
				contacts |= contact_left;
				body.vx = 0;
				break;
			}
			body.x = nx;
			--out.moved_x;
			++remaining;
		}
	}
	if (body.vy > 0) {
		eng::s16 remaining = body.vy;
		while (remaining > 0) {
			const eng::s16 ny = body.y + 1;
			if (solid_y(body.x, ny, body.w, body.h, body.y)) {
				contacts |= contact_down;
				body.vy = 0;
				break;
			}
			body.y = ny;
			++out.moved_y;
			--remaining;
		}
	} else if (body.vy < 0) {
		eng::s16 remaining = body.vy;
		while (remaining < 0) {
			const eng::s16 ny = body.y - 1;
			if (solid_y(body.x, ny, body.w, body.h, body.y)) {
				contacts |= contact_up;
				body.vy = 0;
				break;
			}
			body.y = ny;
			--out.moved_y;
			++remaining;
		}
	}
	body.contacts = contacts;
	out.contacts = contacts;
	return out;
}

/// Mueve un cuerpo cinematico por ejes usando la misma consulta solida para X e Y
/// (atajo de `move_kinematic_axes` cuando no hay superficies semisolidas).
/// \tparam Solid consulta `bool(s32 x, s32 y, u16 w, u16 h)`: `true` si la caja choca; debe
///         cubrir los límites del mundo si son sólidos para el juego.
/// \param body estado del cuerpo; actualiza x/y y anula vx/vy al chocar.
/// \param solid consulta de sólidos, sin ownership; debe sobrevivir a la llamada.
/// \return desplazamiento real y contactos `Left/Right/Up/Down` del cuerpo.
template <class Solid>
[[nodiscard]] KinematicMoveResult move_kinematic(KinematicBody& body, const Solid& solid) noexcept {
	const auto solid_x = [&solid](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h) {
		return solid(x, y, w, h);
	};
	const auto solid_y = [&solid](eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h, eng::s16) {
		return solid(x, y, w, h);
	};
	return move_kinematic_axes(body, solid_x, solid_y);
}

/// Sondea un contacto estático del cuerpo (p. ej. apoyo en suelo tras moverse sin
/// caída). No borra bits no consultados; `move_kinematic` ya reinicia el estado.
/// \tparam Solid consulta `bool(s32 x, s32 y, u16 w, u16 h)` de sólidos en un eje.
/// \param body cuerpo a consultar; añade el bit si hay sólido en ese lado.
/// \param bit bit `contact_*` (o máscara de varios) a sondear.
/// \param solid consulta de sólidos, sin ownership.
/// \return `true` si al menos uno de los lados consultados toca sólido.
template <class Solid>
[[nodiscard]] bool probe_contact(KinematicBody& body, eng::u8 bit, const Solid& solid) noexcept {
	bool hit = false;
	if ((bit & contact_left) != 0u && solid(body.x - 1, body.y, body.w, body.h)) {
		body.contacts |= contact_left;
		hit = true;
	}
	if ((bit & contact_right) != 0u && solid(body.x + 1, body.y, body.w, body.h)) {
		body.contacts |= contact_right;
		hit = true;
	}
	if ((bit & contact_up) != 0u && solid(body.x, body.y - 1, body.w, body.h)) {
		body.contacts |= contact_up;
		hit = true;
	}
	if ((bit & contact_down) != 0u && solid(body.x, body.y + 1, body.w, body.h)) {
		body.contacts |= contact_down;
		hit = true;
	}
	return hit;
}

} // namespace eng::scene
