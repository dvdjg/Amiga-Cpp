#pragma once

/// \file iso.hpp
/// **Proyección isométrica de tablero** (`eng::map::IsoProjection`): coordenadas
/// lógicas de celda `(u,v)` a pantalla y vuelta, picking del rombo visible y
/// clave de profundidad para ordenar actores.
///
/// La colisión y el gameplay se resuelven en `(u,v)`; la proyección solo decide
/// dónde se dibuja. El escalar es parámetro de plantilla: sirve para `s32`,
/// `float` o un tipo fijo que implemente suma/resta/producto/división.
///
/// ```cpp
/// IsoProjection<s32> iso {.origin_x = 160, .origin_y = 32,
///                         .half_width = 16, .half_height = 8};
/// s32 sx, sy;
/// iso.project(3, 2, 0, sx, sy);
/// ```
///
/// Las divisiones de `unproject` truncan hacia cero; el uso esperado son
/// coordenadas de pantalla no negativas y múltiplos del semitile. Para picking
/// fino, `pick_diamond` valida el rombo completo, no solo la celda proyectada.

#include <eng/core/types/types.hpp>

namespace eng::map {

/// Proyección iso de tablero y su inversa.
/// \tparam S escalar de coordenadas (entero o real); debe soportar `+`, `-`,
///         `*`, `/` y comparación con cero.
template <class S>
struct IsoProjection {
	S origin_x{};      ///< píxel X del centro de la celda (0,0).
	S origin_y{};      ///< píxel Y del centro de la celda (0,0).
	S half_width{};    ///< semiancho del rombo en píxeles (>0).
	S half_height{};   ///< semialto del rombo en píxeles (>0).
	S elevation_step{}; ///< píxeles de pantalla por unidad de elevación (puede ser 0).

	/// Proyecta una celda lógica y su elevación a coordenadas de pantalla.
	/// \param u celda lógica X.
	/// \param v celda lógica Y.
	/// \param elevation altura lógica (0 = suelo).
	/// \param sx salida X de pantalla.
	/// \param sy salida Y de pantalla.
	constexpr void project(S u, S v, S elevation, S& sx, S& sy) const noexcept {
		sx = origin_x + (u - v) * half_width;
		sy = origin_y + (u + v) * half_height - elevation * elevation_step;
	}

	/// Invierte `project` para una elevación conocida.
	/// \param sx X de pantalla.
	/// \param sy Y de pantalla.
	/// \param elevation altura lógica usada al proyectar.
	/// \param u salida celda lógica X.
	/// \param v salida celda lógica Y.
	/// \return `false` si la proyección no es invertible (`half_width/height <= 0`).
	constexpr bool unproject(S sx, S sy, S elevation, S& u, S& v) const noexcept {
		if (half_width <= S{} || half_height <= S{}) return false;
		const S dx = sx - origin_x;
		const S dy = sy - origin_y + elevation * elevation_step;
		const S du = dx / half_width;
		const S dv = dy / half_height;
		u = (du + dv) / S{2};
		v = (dv - du) / S{2};
		return true;
	}

	/// Picking del rombo visible de una celda: la celda invertida debe contener
	/// el punto dentro del rombo, no solo en su bounding box.
	/// \param sx X de pantalla.
	/// \param sy Y de pantalla.
	/// \param elevation altura lógica de la capa consultada.
	/// \param u salida celda lógica X.
	/// \param v salida celda lógica Y.
	/// \return `true` si el punto cae dentro del rombo de `(u,v)`.
	constexpr bool pick_diamond(S sx, S sy, S elevation, S& u, S& v) const noexcept {
		if (!unproject(sx, sy, elevation, u, v)) return false;
		S cx{}, cy{};
		project(u, v, elevation, cx, cy);
		const S dx = sx >= cx ? sx - cx : cx - sx;
		const S dy = sy >= cy ? sy - cy : cy - sy;
		return dx * half_height + dy * half_width <= half_width * half_height;
	}
};

/// Clave de orden de dibujo iso: profundidad lógica (`u+v`), subcapa y un
/// desempate estable (id de entidad). Menor clave = más atrás.
struct IsoDepthKey {
	s32 depth = 0;    ///< `u + v` (o la profundidad acumulada del contenedor).
	s16 sublayer = 0; ///< capa dentro de la misma celda (suelo/decor/actor).
	u32 tie = 0;      ///< desempate estable (id o secuencia de inserción).
};

/// Comparación estable de claves de profundidad.
/// \param a clave izquierda.
/// \param b clave derecha.
/// \return `true` si `a` se dibuja antes que `b`.
[[nodiscard]] constexpr bool operator<(const IsoDepthKey& a,
						 const IsoDepthKey& b) noexcept {
	if (a.depth != b.depth) return a.depth < b.depth;
	if (a.sublayer != b.sublayer) return a.sublayer < b.sublayer;
	return a.tie < b.tie;
}

} // namespace eng::map
