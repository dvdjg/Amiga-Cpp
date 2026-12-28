#pragma once

/// \file tilemap_world.hpp
/// **Mundo de tilemap dirigido por el planner** (`eng::scene::TilemapWorld`): fachada de juego
/// que elige la estrategia (`Single` o `Dpf`) desde un `ScenePlan` y elige la representación de
/// cámara desde el `ScrollPlan` de la capa (`map_period_words == 0` ⇒ mundo acotado con
/// `Camera2D`; `!= 0` ⇒ posición libre/toroidal del motor). Envuelve `DpfWorld` para que el
/// juego no nombre el motor (`XlimitedScene`/`DpfWorld`) ni la geometría del planner.
///
/// ```cpp
/// eng::TilemapWorld<Backend, MapT, SC, 20u, 10u> world;
/// // config(): mapas/paleta/row-fns; plan: capas Background (+ Foreground si Dpf)
/// world.config().map = ...;
/// if (!world.begin(app, plan)) { fallo }
/// world.set_camera(x, y);   // el planner decide si recorta (acotado) o sigue libre (toroidal)
/// ```
///
/// El escape para casos avanzados es `world.engine()` (acceso a `DpfWorld`). Estrategias
/// `Bands`/`Unsupported` se rechazan (`begin` devuelve `false`) y quedan para
/// `eng::playfield`/demos de técnica.

#include <eng/core/types/types.hpp>
#include <eng/scene/dpf_plan.hpp>
#include <eng/scene/dpf_world.hpp>
#include <eng/scene/plan.hpp>
#include <eng/scene/virtual_scene.hpp>

namespace eng::scene {

/// Mundo de tilemap con planner de estrategia y cámara (`ROADMAP_GAME_API.md` §7).
/// \tparam Backend backend concreto del `App`.
/// \tparam MapT tipo de mapa de tiles (capacidad/geometría del mundo).
/// \tparam SC constantes de geometría del scroll.
/// \tparam MaxActors capacidad máxima de actores del motor de sprites.
/// \tparam MaxVisuals capacidad máxima de visuales registrados.
/// \tparam MaxComposites composiciones simultáneas del motor.
/// \tparam MaxBands bandas de palette/raster del motor.
/// \tparam MaxPlacements colocaciones de sprites por frame.
/// \tparam MaxPaletteEvents eventos de paleta por frame.
/// \tparam Profile política del motor de scroll.
template <class Backend, class MapT, playfield::ScrollConsts SC, eng::u16 MaxActors = 16u,
	  eng::u16 MaxVisuals = 16u, eng::u16 MaxComposites = 1u, eng::u16 MaxBands = 1u,
	  eng::u16 MaxPlacements = static_cast<eng::u16>(MaxActors * 2u),
	  eng::u16 MaxPaletteEvents = 4u, class Profile = playfield::ScrollProgressive>
class TilemapWorld {
public:
	using Engine = DpfWorld<Backend, MapT, SC, MaxActors, MaxVisuals, MaxComposites, MaxBands,
				MaxPlacements, MaxPaletteEvents, Profile>;
	using Config = typename Engine::Config;
	using VisualId = typename Engine::VisualId;
	using SpriteId = typename Engine::SpriteId;
	using SpriteDesc = typename Engine::SpriteDesc;

	/// Config editable del motor (se rellena antes de `begin`).
	[[nodiscard]] Config& config() noexcept { return m_engine.config(); }
	[[nodiscard]] const Config& config() const noexcept { return m_engine.config(); }

	/// Escape documentado al motor (`DpfWorld`): animador de tiles, presupuesto, reporte.
	[[nodiscard]] Engine& engine() noexcept { return m_engine; }
	[[nodiscard]] const Engine& engine() const noexcept { return m_engine; }

	/// `true` si el planner eligió mundo acotado (`Camera2D` con límites); `false` = cámara libre
	/// (mapa toroidal/anillo, la posición la controla el motor).
	[[nodiscard]] bool bounded_camera() const noexcept { return m_bounded; }
	/// Cámara acotada (válida si `bounded_camera()`); su posición es la que se pasa al motor.
	[[nodiscard]] const Camera2D& camera() const noexcept { return m_camera; }

	/// **Arranca** el mundo con el plan de escena: el planner elige `Single`/`Dpf` y la cámara.
	/// \tparam AppT fachada `App` (se deduce).
	/// \param app aplicación ya configurada (display y memoria).
	/// \param plan capas de la escena (una `Background` full, o `Background`+`Foreground` full).
	/// \return `false` si la estrategia no es `Single`/`Dpf`, falta geometría o no cabe.
	template <class AppT>
	[[nodiscard]] bool begin(AppT& app, const ScenePlan<2u>& plan) noexcept {
		if (!apply_scene_plan(m_engine.config(), plan)) {
			return false;
		}
		const LayerPlan& geom = plan.layer(0);
		m_bounded = geom.scroll.map_period_words == 0u;
		if (!m_engine.begin(app)) {
			return false;
		}
		if (m_bounded) {
			const auto& cfg = m_engine.config();
			const eng::u16 tile_w = geom.scroll.tile_w != 0u ? geom.scroll.tile_w : 16u;
			const eng::u16 tile_h = geom.scroll.tile_h != 0u ? geom.scroll.tile_h : 16u;
			const eng::u32 world_w = static_cast<eng::u32>(cfg.map.width) * tile_w;
			const eng::u32 world_h = static_cast<eng::u32>(cfg.map.height) * tile_h;
			if (world_w != 0u && world_h != 0u && world_w <= 0xffffu && world_h <= 0xffffu) {
				m_world_w = static_cast<eng::u16>(world_w);
				m_world_h = static_cast<eng::u16>(world_h);
				m_camera.reset(WorldRect {0u, 0u, m_world_w, m_world_h},
					       Size2u {geom.scroll.viewport_w, geom.scroll.viewport_h});
			} else {
				m_bounded = false;
			}
		}
		return true;
	}

	/// Fija la cámara en píxeles de mundo: en modo acotado recorta a los límites del mundo con
	/// `Camera2D` y pasa la posición al motor; en modo toroidal la posición es libre.
	/// \param x posición horizontal (px de mundo).
	/// \param y posición vertical (px de mundo).
	void set_camera(eng::s32 x, eng::s32 y) noexcept {
		if (m_bounded) {
			const eng::s32 sx = x < 0 ? 0 : (x > 0xffff ? static_cast<eng::s32>(0xffffu) : x);
			const eng::s32 sy = y < 0 ? 0 : (y > 0xffff ? static_cast<eng::s32>(0xffffu) : y);
			m_camera.set_position(static_cast<eng::u16>(sx), static_cast<eng::u16>(sy));
			m_engine.set_camera(m_camera.x(), m_camera.y());
			return;
		}
		m_engine.set_camera(x, y);
	}
	[[nodiscard]] eng::s32 camera_x() const noexcept {
		return m_bounded ? static_cast<eng::s32>(m_camera.x()) : m_engine.camera_x();
	}
	[[nodiscard]] eng::s32 camera_y() const noexcept {
		return m_bounded ? static_cast<eng::s32>(m_camera.y()) : m_engine.camera_y();
	}
	/// Mundo acotado en píxeles (`0` si la cámara es libre o el mapa no declaró tamaño).
	[[nodiscard]] eng::u16 world_width() const noexcept { return m_world_w; }
	[[nodiscard]] eng::u16 world_height() const noexcept { return m_world_h; }

	[[nodiscard]] eng::Span<eng::u16> sprite_words() noexcept { return m_engine.sprite_words(); }
	/// Registra un visual (hoja de sprite) en el motor y devuelve su id.
	/// \param visual visual con píxeles, dimensiones y frames.
	/// \return id válido o inválido si no cabe.
	[[nodiscard]] VisualId add_visual(const eng::graphics::Visual& visual) noexcept {
		return m_engine.add_visual(visual);
	}
	/// Da de alta un actor en el director de sprites.
	/// \param desc descripción del actor (visual, posición, política).
	/// \return id del actor o inválido si no cabe.
	[[nodiscard]] SpriteId add_actor(const SpriteDesc& desc) noexcept {
		return m_engine.add_actor(desc);
	}
	/// Retira un actor por id.
	/// \param id id devuelto por `add_actor`.
	/// \return `true` si existía y se retiró.
	[[nodiscard]] bool remove_actor(SpriteId id) noexcept { return m_engine.remove_actor(id); }
	/// Mueve un actor a una nueva posición de pantalla.
	/// \param id id del actor.
	/// \param x nueva coordenada X (px de pantalla).
	/// \param y nueva coordenada Y (px de pantalla).
	/// \return `true` si el actor existe.
	[[nodiscard]] bool move_actor(SpriteId id, eng::s16 x, eng::s16 y) noexcept {
		return m_engine.move_actor(id, x, y);
	}
	/// Avanza las animaciones de los actores registrados.
	/// \param ticks número de ticks de animación a avanzar.
	void advance_animations(eng::u16 ticks = 1u) noexcept {
		m_engine.advance_animations(ticks);
	}
	/// Fija el presupuesto de actualizaciones de animación por frame.
	/// \param budget límites de actualizaciones de datos y BOB.
	void set_animation_budget(const eng::ActorAnimationBudget& budget) noexcept {
		m_engine.set_animation_budget(budget);
	}

private:
	Engine m_engine {};
	Camera2D m_camera {};
	eng::u16 m_world_w = 0u;
	eng::u16 m_world_h = 0u;
	bool m_bounded = false;
};

} // namespace eng::scene
