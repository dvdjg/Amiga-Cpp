#pragma once

/// \file animated_object.hpp
/// Metadatos genéricos para animaciones que ocupan más de un tile.
///
/// Un objeto animado es un grupo fusionado del cook: varias celdas con la misma
/// línea temporal se presentan como una caja rectangular. No presupone un
/// tamaño ni un nombre de objeto; el consumidor usa `pixel_width`/`pixel_height`
/// para reservar el BOB o el sprite correspondiente.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/field/tile_animation.hpp>

namespace eng::playfield {

/// Forma de composición de un objeto animado.
enum class AnimatedObjectMode : u8 {
	OpaqueBob = 1u, ///< sus frames cubren toda la caja (copia sin restore)
	MaskedBob = 2u, ///< sus frames tienen transparencia (cookie-cut/save-under)
};

/// Vista descriptiva de un grupo fusionado que se dibuja como objeto.
struct AnimatedObjectView {
	u16 group = 0u;       ///< Índice en la tabla de grupos del animador.
	u16 first_cell = 0u;  ///< Primera celda del grupo en la tabla de celdas.
	u16 pixel_width = 0u; ///< Ancho de la caja en píxeles (múltiplo de 16).
	u16 pixel_height = 0u;///< Alto de la caja en píxeles.
	u8 frame_count = 0u;  ///< Número de frames del grupo.
	AnimatedObjectMode mode = AnimatedObjectMode::OpaqueBob; ///< Composición.
};

/// Recoge grupos fusionados mayores que un tile como objetos animados.
///
/// La decisión es geométrica y declarativa: un grupo con `pixel_width` o
/// `pixel_height` mayor que `tile` ya no es un tile suelto y necesita una
/// composición de objeto. No hay ninguna referencia a un nombre, gid o tamaño
/// concreto. El consumidor decide si lo dibuja como BOB o como sprite.
///
/// \tparam MaxObjects capacidad del array de salida.
/// \param groups grupos del animador.
/// \param cells celdas del animador (para validar `first_cell`).
/// \param tile lado del tile del mapa en píxeles.
/// \param out destino; se escribe como máximo `MaxObjects` entradas.
/// \return número de objetos escritos; si hay más grupos fusionados que
///         `MaxObjects`, se truncan y el llamador puede detectar el caso por el
///         retorno igual a `MaxObjects`.
template <u16 MaxObjects>
u16 collect_animated_objects(Span<const TileAnimationGroupView> groups,
			     Span<const TileAnimationCellView> cells, u16 tile,
			     Span<AnimatedObjectView> out) noexcept {
	u16 count = 0u;
	for (u16 g = 0u; g < groups.size() && count < MaxObjects; ++g) {
		const TileAnimationGroupView& grp = groups[g];
		const u16 w = grp.pixel_width != 0u ? grp.pixel_width : tile;
		const u16 h = grp.pixel_height != 0u ? grp.pixel_height : tile;
		if (w <= tile && h <= tile) continue;
		if (grp.first_cell >= cells.size() || grp.frame_count == 0u) continue;
		out[count++] = AnimatedObjectView {
			g,
			grp.first_cell,
			w,
			h,
			grp.frame_count,
			(grp.flags & kTileAnimationFlagMasked) != 0u
				? AnimatedObjectMode::MaskedBob
				: AnimatedObjectMode::OpaqueBob,
		};
	}
	return count;
}

} // namespace eng::playfield
