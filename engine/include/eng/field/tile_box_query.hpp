#pragma once

/// \file tile_box_query.hpp
/// **Consulta de sólidos de un mapa de tiles para cajas de mundo**
/// (`eng::playfield::TileBoxQuery`): adapta el predicado `solid_tile(tx, ty)` de
/// un juego a la consulta `bool(s32 x, s32 y, u16 w, u16 h)` que consumen
/// `eng::scene::move_kinematic`, `probe_contact` o cualquier otro movimiento de
/// caja. No posee tiles ni sprites y sirve a plataformas, acción, RPG o puzzles.
///
/// ```cpp
/// using Query = eng::playfield::TileBoxQuery<MiSolido, 16u, 16u>;
/// constexpr Query query {.world_w = 4096, .world_h = 512};
/// body.vx = 2;
/// (void)eng::scene::move_kinematic(body, query);
/// ```

#include <eng/core/types/types.hpp>

namespace eng::playfield {

/// Consulta de colisión por tiles de tamaño fijo `(TileW, TileH)`.
/// \tparam TileSolid predicado `bool(s32 tx, s32 ty)` del juego: `true` si la
///         celda lógica es sólida; se invoca solo para celdas dentro del mundo.
/// \tparam TileW ancho de celda en píxeles (>0, constante de compilación).
/// \tparam TileH alto de celda en píxeles (>0, constante de compilación).
template <class TileSolid, eng::u16 TileW = 16u, eng::u16 TileH = 16u>
struct TileBoxQuery {
	static_assert(TileW > 0u && TileH > 0u, "TileBoxQuery: tamaño de tile > 0");
	TileSolid solid_tile {}; ///< predicado de celda sólida, copiado del juego.
	eng::s32 world_w = 0;    ///< ancho del mundo en píxeles (0 = sin límite X).
	eng::s32 world_h = 0;    ///< alto del mundo en píxeles (0 = sin límite Y).

	/// Comprueba si la caja `(x, y, w, h)` toca un sólido o sale del mundo.
	/// \param x borde izquierdo en píxeles de mundo.
	/// \param y borde superior en píxeles de mundo.
	/// \param w ancho de la caja en píxeles (0 = caja vacía, libre).
	/// \param h alto de la caja en píxeles (0 = caja vacía, libre).
	/// \return `true` si la caja es inválida, sale de `world_w`/`world_h` o
	///         contiene alguna celda con `solid_tile(tx, ty) == true`.
	[[nodiscard]] constexpr bool operator()(eng::s32 x, eng::s32 y, eng::u16 w,
						eng::u16 h) const noexcept {
		if (w == 0u || h == 0u) return false;
		if (x < 0 || y < 0) return true;
		if (world_w > 0 && x + w > world_w) return true;
		if (world_h > 0 && y + h > world_h) return true;
		const eng::s32 tx0 = x / TileW;
		const eng::s32 ty0 = y / TileH;
		const eng::s32 tx1 = (x + w - 1) / TileW;
		const eng::s32 ty1 = (y + h - 1) / TileH;
		for (eng::s32 ty = ty0; ty <= ty1; ++ty) {
			for (eng::s32 tx = tx0; tx <= tx1; ++tx) {
				if (solid_tile(tx, ty)) return true;
			}
		}
		return false;
	}
};

/// Consulta de plataformas de un solo sentido por tiles: solo bloquea el movimiento
/// vertical descendente cuando el borde inferior de la caja cruza el borde superior de
/// una celda `one_way(tx, ty) == true` (nunca al subir ni al moverse en horizontal).
/// Se combina con `TileBoxQuery` en `solid_y` de `move_kinematic_axes`:
/// `solid_y(x,y,w,h,old_y) = solid(x,y,w,h) || one_way_query(x,y,w,h,old_y)`.
/// \tparam TileOneWay predicado `bool(s32 tx, s32 ty)` del juego: `true` si la celda es
///         una plataforma de un solo sentido; se invoca solo dentro del mundo.
/// \tparam TileW ancho de celda en píxeles (>0, constante de compilación).
/// \tparam TileH alto de celda en píxeles (>0, constante de compilación).
template <class TileOneWay, eng::u16 TileW = 16u, eng::u16 TileH = 16u>
struct OneWayTileQuery {
	static_assert(TileW > 0u && TileH > 0u, "OneWayTileQuery: tamano de tile > 0");
	TileOneWay one_way {}; ///< predicado de plataforma one-way, copiado del juego.
	eng::s32 world_w = 0;  ///< ancho del mundo en píxeles (0 = sin límite X).
	eng::s32 world_h = 0;  ///< alto del mundo en píxeles (0 = sin límite Y).

	/// Comprueba si la caja `(x, y, w, h)` que baja de `old_y` a `y` aterriza sobre una celda
	/// one-way (cruce del borde superior `ty*TileH` entre el borde inferior anterior y el nuevo).
	/// \param x      borde izquierdo de la caja en píxeles de mundo.
	/// \param y      nuevo borde superior (debe ser `> old_y` para que aplique; si no, `false`).
	/// \param w      ancho de la caja en píxeles.
	/// \param h      alto de la caja en píxeles.
	/// \param old_y  borde superior anterior (para detectar el cruce del borde del tile).
	/// \return `true` si algún tile one-way bloquea el descenso en este paso.
	[[nodiscard]] constexpr bool operator()(eng::s32 x, eng::s32 y, eng::u16 w, eng::u16 h,
						eng::s16 old_y) const noexcept {
		if (w == 0u || h == 0u || y <= static_cast<eng::s32>(old_y)) return false;
		if (x < 0 || y < 0) return false;
		if (world_w > 0 && x + w > world_w) return false;
		if (world_h > 0 && y + h > world_h) return false;
		const eng::s32 old_bottom = static_cast<eng::s32>(old_y) + h;
		const eng::s32 new_bottom = y + h;
		const eng::s32 tx0 = x / TileW;
		const eng::s32 tx1 = (x + w - 1) / TileW;
		const eng::s32 ty0 = old_bottom / TileH;
		const eng::s32 ty1 = (new_bottom - 1) / TileH;
		for (eng::s32 ty = ty0; ty <= ty1; ++ty) {
			const eng::s32 top = ty * TileH;
			if (top < old_bottom || top >= new_bottom) continue;
			for (eng::s32 tx = tx0; tx <= tx1; ++tx) {
				if (one_way(tx, ty)) return true;
			}
		}
		return false;
	}
};

} // namespace eng::playfield
