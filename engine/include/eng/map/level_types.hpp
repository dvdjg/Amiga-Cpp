#pragma once

/// \file level_types.hpp
/// Tipos de configuración, error y estadísticas de `eng::Level`. Se separan de
/// la fachada para mantener la cabecera de nivel manejable.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/map/collision.hpp>
#include <eng/map/objects.hpp>
#include <eng/map/polygon_collision.hpp>
#include <eng/map/shadow_layer.hpp>

namespace eng {

inline constexpr u16 kLevelMaxShapes = 64u;
/// Capacidad de la tabla lógica que `Level::open` decodifica del chunk `EGMP`.
inline constexpr u16 kLevelMaxLogicObjects = 128u;
/// Versión de la superficie estable de `eng::Level`.
inline constexpr u16 kLevelApiVersion = 1u;

/// Causa del fallo de `Level::open`.
enum class LevelError : u8 {
	None = 0,
	InvalidBundle = 1,
	UnsupportedVersion = 2,
	NoLayers = 3,
	InvalidGeometry = 4,
	ObjectCapacity = 5,
	PolygonCapacity = 6,
	InvalidOptions = 7,
	LogicObjectCapacity = 8,
};

/// Opciones de apertura para la cámara/capa base.
struct LevelOpenOptions {
	u16 viewport_w = 320u;
	u16 viewport_h = 256u;
	/// `true` = la cámara envuelve en X con el ancho del mapa.
	bool camera_wrap_x = false;
	/// `true` = la cámara envuelve en Y con el alto del mapa.
	bool camera_wrap_y = false;
	/// Almacenamiento de polígonos decodificados de EPOL (propiedad del llamador).
	eng::Span<eng::map::CollisionPolygonView> polygon_storage {};
	/// Vértices s16 para `polygon_storage`.
	eng::Span<s16> polygon_vertices {};
	/// Arena de objetos EOBJ (propiedad del llamador). Las cuatro deben
	/// estar presentes si el bundle trae EOBJ; sin ellas falla ObjectCapacity.
	eng::Span<eng::map::MapObjectView> object_storage {};
	eng::Span<eng::map::MapObjectImageView> object_image_storage {};
	eng::Span<eng::map::MapObjectAnimationView> object_animation_storage {};
	eng::Span<eng::u32> object_pair_storage {};
};

/// Estadísticas de composición de un nivel residente.
struct LevelStats {
	u16 layers = 0u; ///< capas declaradas en el bundle.
	u16 tiles = 0u; ///< tiles del banco.
	u16 visual_ids = 0u; ///< entradas del catálogo VisualId.
	u16 palette_colors = 0u; ///< colores físicos del bundle.
	u8 planes = 0u; ///< planos del display.
	u32 bundle_bytes = 0u; ///< bytes totales del bundle.
	u16 objects = 0u; ///< objetos ligados.
	u16 logic_objects = 0u; ///< objetos lógicos ligados.
	u16 animation_groups = 0u; ///< grupos de animación del bundle.
	u16 animation_layers = 0u; ///< capas animadas del bundle.
	u16 collision_width = 0u; ///< celdas X de la máscara de colisión.
	u16 collision_height = 0u; ///< celdas Y de la máscara de colisión.
	u32 gameplay_bytes = 0u; ///< bytes del chunk de gameplay v3 (0 = sin chunk).
	u16 gameplay_shapes = 0u; ///< shapes rectangulares incluidas en el bundle.
	u16 polygons = 0u; ///< colliders poligonales ligados (EPOL o externos).
	u16 shadow_width = 0u; ///< ancho de la máscara de sombra en píxeles.
	u16 shadow_height = 0u; ///< alto de la máscara de sombra en píxeles.
	u32 shadow_bytes = 0u; ///< bytes de la máscara de sombra.
	s16 shadow_x = 0; ///< recorte X de la máscara en el mapa.
	s16 shadow_y = 0; ///< recorte Y de la máscara en el mapa.
	eng::map::ShadowMaskRoute shadow_route = eng::map::ShadowMaskRoute::None; ///< vía usada.
};

} // namespace eng
