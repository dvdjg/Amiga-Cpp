#pragma once

/// \file tiled.hpp
/// **Fachada de animaciones Tiled**: vocabulario de grupos, celdas y objetos
/// cocinados por el pipeline. El juego no necesita incluir `eng/field/` ni
/// conocer el `TileAnimator` interno para detectar objetos fusionados o
/// consultar la geometría de una animación.
///
/// Las animaciones de tiles siguen siendo datos de bake (grupos, celdas,
/// frames y máscaras). Esta cabecera re-exporta los tipos canónicos con nombres
/// de juego y deja el render (parche por Blitter, save-under, BOBs) en
/// `eng::playfield`.

#include <eng/field/animated_object.hpp>
#include <eng/field/tile_animation.hpp>
#include <eng/field/tile_layer_stack.hpp>

namespace eng {

/// Animador de frames, duraciones y celdas de un bake Tiled.
using TiledAnimator = playfield::TileAnimator;
/// Grupo de frames contiguos (geometría, flags y duración).
using TiledAnimationGroup = playfield::TileAnimationGroupView;
/// Celda animada: coordenada de mapa y capa.
using TiledAnimationCell = playfield::TileAnimationCellView;
/// Capa de celdas animadas del bake (mapa nativo o BE).
using TiledAnimationLayer = playfield::TileAnimationLayerView;
/// Objeto fusionado mayor que un tile (por ejemplo, la fogata de 207).
using TiledAnimatedObject = playfield::AnimatedObjectView;
/// Composición de un objeto animado: copia opaca o BOB enmascarado.
using TiledObjectMode = playfield::AnimatedObjectMode;
/// Pila de capas vivas y modos de capa del bake.
using TiledLayerStack = playfield::TileLayerStack;
using TiledLayerBinding = playfield::TileLayerBinding;
using TiledLayerMode = playfield::TileLayerMode;
using TiledAnimationPriority = playfield::TileAnimationPriority;
using TiledAnimationBudgetPolicy = playfield::TileAnimationBudgetPolicy;
inline constexpr eng::u8 kTiledAnimationMaxFrames = playfield::kTileAnimationMaxFrames;
inline constexpr eng::u8 kTiledAnimationMaxGroups = playfield::kTileAnimationMaxGroups;
inline constexpr eng::u8 kTiledAnimationMaxLayers = playfield::kTileAnimationMaxLayers;
inline constexpr eng::u16 kTiledAnimationMaxCells = playfield::kTileAnimationMaxCells;

/// Recoge grupos fusionados mayores que un tile por geometría, sin nombres ni
/// índices concretos. El consumidor decide cómo dibujarlos (BOB, sprite...).
template <eng::u16 MaxObjects>
[[nodiscard]] eng::u16 collect_tiled_objects(
	eng::Span<const TiledAnimationGroup> groups,
	eng::Span<const TiledAnimationCell> cells, eng::u16 tile,
	eng::Span<TiledAnimatedObject> out) noexcept {
	return playfield::collect_animated_objects<MaxObjects>(groups, cells, tile,
							      out);
}

} // namespace eng
