#pragma once

/// \file moving_platform.hpp
/// Plataforma movil generica (`eng::scene::MovingPlatform`): caja AABB que avanza cada
/// frame con velocidad entera y rebota en sus limites. No conoce tiles, jugadores ni
/// genero: el juego la usa como solido dinamico en su consulta de colision y, si un
/// `KinematicBody` esta apoyado, le suma el desplazamiento real (`step().dx/dy`) antes
/// de moverlo. Sin heap ni registros.

#include <eng/core/types/types.hpp>

namespace eng::scene {

/// Resultado de `MovingPlatform::step`: desplazamiento real tras recortar en limites.
struct PlatformStep {
	eng::s16 dx = 0;
	eng::s16 dy = 0;
};

struct MovingPlatform {
	eng::s16 x = 0;       ///< borde izquierdo en pixeles de mundo
	eng::s16 y = 0;       ///< borde superior en pixeles de mundo
	eng::u16 w = 16u;     ///< ancho de la caja
	eng::u16 h = 8u;      ///< alto de la caja
	eng::s16 vx = 0;      ///< velocidad X en px/frame
	eng::s16 vy = 0;      ///< velocidad Y en px/frame
	eng::s16 min_x = 0;   ///< limite izquierdo de la posicion (x)
	eng::s16 max_x = 0;   ///< limite derecho de la posicion (x)
	eng::s16 min_y = 0;   ///< limite superior de la posicion (y)
	eng::s16 max_y = 0;   ///< limite inferior de la posicion (y)

	/// Avanza un frame y rebota al tocar los limites. Si `min == max` en un eje, la
	/// posicion se queda en ese valor y la velocidad de ese eje se invierte.
	[[nodiscard]] constexpr PlatformStep step() noexcept {
		PlatformStep out {};
		if (vx != 0) {
			const eng::s32 nx = static_cast<eng::s32>(x) + vx;
			if (nx < min_x) {
				out.dx = static_cast<eng::s16>(min_x - x);
				x = min_x;
				vx = static_cast<eng::s16>(-vx);
			} else if (nx > max_x) {
				out.dx = static_cast<eng::s16>(max_x - x);
				x = max_x;
				vx = static_cast<eng::s16>(-vx);
			} else {
				out.dx = static_cast<eng::s16>(nx - x);
				x = static_cast<eng::s16>(nx);
			}
		}
		if (vy != 0) {
			const eng::s32 ny = static_cast<eng::s32>(y) + vy;
			if (ny < min_y) {
				out.dy = static_cast<eng::s16>(min_y - y);
				y = min_y;
				vy = static_cast<eng::s16>(-vy);
			} else if (ny > max_y) {
				out.dy = static_cast<eng::s16>(max_y - y);
				y = max_y;
				vy = static_cast<eng::s16>(-vy);
			} else {
				out.dy = static_cast<eng::s16>(ny - y);
				y = static_cast<eng::s16>(ny);
			}
		}
		return out;
	}

	/// `true` si la caja `(ax,ay,aw,ah)` solapa la plataforma (AABB).
	[[nodiscard]] constexpr bool overlaps(eng::s32 ax, eng::s32 ay, eng::u16 aw,
					      eng::u16 ah) const noexcept {
		return aw != 0u && ah != 0u && ax < static_cast<eng::s32>(x) + w &&
		       ax + aw > x && ay < static_cast<eng::s32>(y) + h && ay + ah > y;
	}
};

/// Consulta de solido para una plataforma movil (misma firma que `KinematicBody`
/// espera en `solid_x`/`solid_y`) cuando se usa junto a tiles.
[[nodiscard]] inline bool platform_solid_at(const MovingPlatform& p, eng::s32 x, eng::s32 y,
					    eng::u16 w, eng::u16 h) noexcept {
	return p.w != 0u && p.h != 0u && x < static_cast<eng::s32>(p.x) + p.w && x + w > p.x &&
	       y < static_cast<eng::s32>(p.y) + p.h && y + h > p.y;
}

} // namespace eng::scene
