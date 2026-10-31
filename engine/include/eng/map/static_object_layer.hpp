#pragma once

/// \file static_object_layer.hpp
/// **Capa de props estáticos de un mapa Tiled** (`eng::map::StaticObjectLayer`):
/// pinta una vez los objetos sin animación y, por frame, reestampa solo los que
/// quedan delante de un actor y lo intersectan.
///
/// ```text
/// init:  draw_static(plan, target, view)  -> props una vez en el ring
/// frame: draw_overlays(plan, target, view, actors)
///                                            -> solo props delante/intersectados
/// ```
///
/// La decisión de orden usa el mismo `MapObjectView::sort_key()` que el resto
/// del runtime; no hay reglas por id de Tiled. Un objeto animado no se cachea y
/// el llamador debe pintarlo por su propio camino.
///
/// La vista es no propietaria: `MapObjectsView`, los sprites y el destino deben
/// sobrevivir a la capa. `invalidate()` obliga a repintar props estáticos (por
/// ejemplo tras mover la cámara o cambiar el ring); el llamador debe haber
/// restaurado el fondo/base antes de volver a llamar a `draw_static`.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/map_sprite.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/map/objects.hpp>

namespace eng::map {

/// Rectángulo y pie de un actor para el orden de props.
struct ActorFootprint {
	s16 x = 0;      ///< borde izquierdo en píxeles de mundo.
	s16 y = 0;      ///< borde superior en píxeles de mundo.
	u16 w = 0u;     ///< ancho visible del actor en píxeles.
	u16 h = 0u;     ///< alto visible del actor en píxeles.
	s16 foot_y = 0; ///< pie del actor; clave de orden.
	bool active = true; ///< `false` = no participa (actor oculto).
};

/// Capa de props estáticos cacheada y overlays automáticos.
class StaticObjectLayer {
public:
	constexpr StaticObjectLayer() noexcept = default;

	/// Liga la tabla de objetos y el catálogo de sprites. No copia.
	/// \param objects objetos cocinados; deben sobrevivir a la capa.
	/// \param sprites catálogo paralelo a `MapObjectView::image`.
	void bind(const MapObjectsView& objects, Span<const graphics::Sprite> sprites) noexcept {
		m_objects = objects;
		m_sprites = sprites;
		m_static_drawn = false;
	}

	/// Pinta todos los props sin animación una vez. Si la `view` cambió desde el
	/// último dibujo, invalida la caché y vuelve a pintar; el llamador sigue
	/// siendo responsable de restaurar el fondo anterior.
	/// \param plan plan donde se encolan los blits.
	/// \param target destino del anillo/bitmap.
	/// \param view cámara/mapa/destino.
	/// \return `false` si un prop no pudo encolarse.
	[[nodiscard]] bool draw_static(graphics::FramePlan& plan,
				       const graphics::BobTarget& target,
				       const graphics::MapSpriteView& view) noexcept {
		if (!m_objects.valid() || m_sprites.size() < m_objects.image_count()) return false;
		if (m_static_drawn) {
			if (same_view(view, m_view)) return true;
			m_static_drawn = false;
		}
		m_view = view;
		for (u16 i = 0u; i < m_objects.count(); ++i) {
			if (m_objects.animated(i)) continue;
			if (!draw_object(plan, target, view, m_objects.object(i))) return false;
		}
		m_static_drawn = true;
		return true;
	}

	/// Reestampa después de los actores los props estáticos que quedan delante
	/// de alguno y lo intersectan. Un prop se pinta una vez por frame aunque
	/// varios actores lo solapen.
	/// \param plan plan donde se encolan los blits.
	/// \param target destino del anillo/bitmap.
	/// \param view cámara/mapa/destino.
	/// \param actors actores activos con su pie y rectángulo visible.
	/// \return `false` si un prop no pudo encolarse.
	[[nodiscard]] bool draw_overlays(graphics::FramePlan& plan,
					 const graphics::BobTarget& target,
					 const graphics::MapSpriteView& view,
					 Span<const ActorFootprint> actors) noexcept {
		if (!m_objects.valid() || m_sprites.size() < m_objects.image_count()) return false;
		for (u16 i = 0u; i < m_objects.count(); ++i) {
			const MapObjectView& object = m_objects.object(i);
			if (m_objects.animated(i)) continue;
			bool in_front = false;
			for (const ActorFootprint& actor : actors) {
				if (!actor.active) continue;
				if (object.sort_key() > actor.foot_y && overlaps(object, actor)) {
					in_front = true;
					break;
				}
			}
			if (!in_front) continue;
			if (!draw_object(plan, target, view, object)) return false;
		}
		return true;
	}

	/// Invalida la caché de props estáticos. Llamar después de restaurar el base
	/// si cambia la cámara, el ring o el destino.
	void invalidate() noexcept { m_static_drawn = false; }

	[[nodiscard]] constexpr bool static_drawn() const noexcept { return m_static_drawn; }
	[[nodiscard]] constexpr const MapObjectsView& objects() const noexcept { return m_objects; }
	/// ¿Hay que repintar props para esta cámara/ring? Incluye la invalidación
	/// explícita y el cambio de cualquier campo de `MapSpriteView`.
	/// \param view cámara/mapa/destino del frame actual.
	/// \return `true` si la caché está vacía o la vista cambió.
	[[nodiscard]] constexpr bool redraw_needed(const graphics::MapSpriteView& view) const noexcept {
		return !m_static_drawn || !same_view(view, m_view);
	}

	/// ¿Dos vistas describen la misma cámara/ring/destino?
	/// \param a vista anterior.
	/// \param b vista nueva.
	/// \return `true` si no hace falta repintar props estáticos.
	[[nodiscard]] static constexpr bool same_view(const graphics::MapSpriteView& a,
						      const graphics::MapSpriteView& b) noexcept {
		return a.viewport_x == b.viewport_x && a.viewport_y == b.viewport_y &&
		       a.map_width == b.map_width && a.display_height == b.display_height &&
		       a.viewport_w == b.viewport_w && a.viewport_h == b.viewport_h &&
		       a.target_width == b.target_width && a.target_height == b.target_height &&
		       a.ring_height == b.ring_height;
	}

private:
	/// ¿El rectángulo del objeto intersecta el del actor?
	/// \param object prop en coordenadas de mundo.
	/// \param actor actor con su caja visible.
	/// \return `true` si se solapan.
	[[nodiscard]] static bool overlaps(const MapObjectView& object,
					   const ActorFootprint& actor) noexcept {
		const s32 object_right = object.x + object.w;
		const s32 object_bottom = object.y + object.h;
		const s32 actor_right = actor.x + actor.w;
		const s32 actor_bottom = actor.y + actor.h;
		return actor.x < object_right && actor_right > object.x &&
		       actor.y < object_bottom && actor_bottom > object.y;
	}


	/// Dibuja un objeto con el catálogo de sprites de la capa.
	/// \param plan plan destino.
	/// \param target bitmap/anillo destino.
	/// \param view cámara/mapa/destino.
	/// \param object registro de objeto a dibujar.
	/// \return `false` si falta el sprite o el plan rechaza el trabajo.
	[[nodiscard]] bool draw_object(graphics::FramePlan& plan,
				       const graphics::BobTarget& target,
				       const graphics::MapSpriteView& view,
				       const MapObjectView& object) noexcept {
		if (object.image >= m_sprites.size()) return false;
		const graphics::Sprite& sprite = m_sprites[object.image];
		if (!sprite.valid()) return false;
		const MapObjectImageView& image = m_objects.image_of(object);
		const graphics::MapSpritePlacement placement =
			graphics::place_map_sprite(object.x, object.y, image.width, sprite.height(), view);
		return graphics::draw_map_sprite(plan, sprite, target, 0u, placement, view.ring_height);
	}

	MapObjectsView m_objects {};
	Span<const graphics::Sprite> m_sprites {};
	graphics::MapSpriteView m_view {};
	bool m_static_drawn = false;
};

} // namespace eng::map
