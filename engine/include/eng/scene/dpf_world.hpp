#pragma once

/// \file dpf_world.hpp
/// **Mundo DPF de juego** para A500: una fachada de nivel A que posee el motor de scroll
/// corcóscru/DPF (`XlimitedScene`), su adaptador (`XlimitedScrollLayer`) y la pasada de actores
/// (`SpriteDirector` + `SpriteDirectorPass`), y los registra en el `App` con **una** llamada.
///
/// El juego declara su mundo, escribe el arte de los sprites y usa **vocabulario de juego**
/// (`add_visual`, `add_actor`, `move_actor`, `set_camera`); no nombra `XlimitedScene`,
/// `SpriteDirector`, `FramePlan`, `CopperIntent`, planos ni punteros. Los tipos de motor y sus
/// capacidades se fijan en compilación (sin heap); el backend se instancia en `main`.
///
/// ```cpp
/// // Miembro del juego (capacidades en compilación):
/// eng::scene::DpfWorld<eng::amiga::AmigaBackend, MapView, kScroll,
///                      15u, 10u> world;
///
/// // init():
/// // 1. Declarar el plan de escena (BG scroll + FG canvas) y los mapas/paleta:
/// eng::scene::ScenePlan<2u> plan {};
/// (void)plan.add(eng::scene::LayerRole::Background, {}, bg_scroll);
/// (void)plan.add(eng::scene::LayerRole::Foreground,
///                eng::scene::LayerPlacement {0u, 0u, 2u}, fg_scroll);
/// // 2. Sembrar el config del mundo desde el plan:
/// //    (o rellenar world.config() a mano y llamar world.begin(app))
/// if (!world.begin(app, plan)) { falla }
/// // 3. Escribir el arte y dar de alta visuales/actores:
/// auto words = world.sprite_words();
/// // ... rellenar words ...
/// const auto visual = world.add_visual(visual_desc);
/// const auto player = world.add_actor(player_desc);
/// ```
///
/// **Relación con los niveles inferiores**: `world.scene()`, `world.director()` y `world.config()`
/// son el escape documentado para los casos avanzados (animador de tiles, paletas de banda,
/// presupuesto de sprites, save-under propio). El camino de juego normal no los necesita.
///
/// **Geometría**: el motor es el corcóscru/DPF de `XlimitedScene`; la vista, el anillo y los
/// planos se fijan con `ScrollConsts` (NTTP). Para single-playfield o tiras usar
/// `eng::TileScroll`/`playfield::StripScrollLayer` directamente. El planner que elige entre
/// estrategias sigue siendo un frente de `ROADMAP_GAME_API.md` §7; esta fachada es la estrategia
/// `Dpf` canónica para juegos de A500.

#include <eng/api/budget.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/field/xlimited_scroll_layer.hpp>
#include <eng/graphics/anim.hpp>
#include <eng/scene/actor_types.hpp>
#include <eng/scene/dpf_plan.hpp>
#include <eng/scene/plan.hpp>
#include <eng/scene/sprite_director.hpp>
#include <eng/scene/sprite_pass.hpp>

namespace eng::scene {

/// **Mundo de juego DPF** (fondo con scroll + capa de objetos FG + actores).
///
/// \tparam Backend        backend concreto del `App` (p. ej. `eng::amiga::AmigaBackend`); solo se
///                        usa para atar la capa y la pasada a `App`.
/// \tparam MapT           tipo de mapa de tiles (`FixedTileLayerMap<…>`/`TileLayerMap`); fija la
///                        capacidad de celdas y el ancho lógico del mundo.
/// \tparam SC             constantes de geometría del scroll (`playfield::ScrollConsts`: tile,
///                        alto del anillo, bytes por fila y número de planos).
/// \tparam MaxActors      capacidad de actores vivos (incluye jugador y enemigos; no incluye
///                        proyectiles si el juego los cuenta aparte).
/// \tparam MaxVisuals     capacidad de visuales simples registrados (hojas reutilizables).
/// \tparam MaxComposites  capacidad de visuales compuestos (0 si el juego no usa partes).
/// \tparam MaxBands       capacidad de paletas por banda del director.
/// \tparam MaxPlacements  capacidad del buffer de placements HW del frame; debe cubrir el peor
///                        caso (actores + pares attached + rearmes); por defecto `2 × MaxActors`.
/// \tparam MaxPaletteEvents capacidad de eventos de paleta por frame del director.
/// \tparam Profile        política del motor de scroll (`ScrollProgressive` por defecto).
template <class Backend, class MapT, playfield::ScrollConsts SC, eng::u16 MaxActors = 16u,
	  eng::u16 MaxVisuals = 16u, eng::u16 MaxComposites = 1u, eng::u16 MaxBands = 1u,
	  eng::u16 MaxPlacements = static_cast<eng::u16>(MaxActors * 2u),
	  eng::u16 MaxPaletteEvents = 4u, class Profile = playfield::ScrollProgressive>
class DpfWorld : public eng::util::Noncopyable {
	static_assert(MaxActors > 0u, "DpfWorld: MaxActors debe ser > 0");
	static_assert(MaxVisuals > 0u, "DpfWorld: MaxVisuals debe ser > 0");
	static_assert(MaxPlacements >= MaxActors, "DpfWorld: MaxPlacements debe cubrir los actores");

public:
	using Scene = playfield::XlimitedScene<SC, MapT, Profile>;
	using Layer = playfield::XlimitedScrollLayer<Scene, Backend>;
	using Director = scene::SpriteDirector<MaxActors, MaxVisuals, MaxComposites, MaxBands,
					       MaxPlacements, MaxPaletteEvents>;
	using Pass = scene::SpriteDirectorPass<Director, Scene, Backend>;
	using Config = playfield::XlimitedSceneConfigT<MapT>;
	using VisualId = scene::VisualId;
	using SpriteId = scene::SpriteId;
	using SpriteDesc = scene::SpriteDesc;

	constexpr DpfWorld() noexcept : m_layer(m_scene), m_pass(m_director, m_scene) {}

	/// Config editable del motor (mapas, paleta, callbacks de fila, animador, presupuesto de
	/// sprites y `sprite_data_bytes`). Rellenarlo **antes** de `begin`.
	[[nodiscard]] Config& config() noexcept { return m_config; }
	[[nodiscard]] const Config& config() const noexcept { return m_config; }

	/// Escape documentado al motor de scroll (animador, mapa, cámara, telemetría).
	[[nodiscard]] Scene& scene() noexcept { return m_scene; }
	[[nodiscard]] const Scene& scene() const noexcept { return m_scene; }
	/// Escape documentado al director de actores (presupuesto, bandas, reporte).
	[[nodiscard]] Director& director() noexcept { return m_director; }
	[[nodiscard]] const Director& director() const noexcept { return m_director; }
	[[nodiscard]] Layer& layer() noexcept { return m_layer; }
	[[nodiscard]] Pass& pass() noexcept { return m_pass; }

	/// Cámara de juego en **píxeles de mundo**. El motor la sigue por frame; el juego la mueve
	/// con `set_camera` (o consulta `camera_x/y` para calcular posiciones de pantalla).
	void set_camera(eng::s32 x, eng::s32 y) noexcept {
		m_cam_x = x;
		m_cam_y = y;
	}
	[[nodiscard]] eng::s32 camera_x() const noexcept { return m_cam_x; }
	[[nodiscard]] eng::s32 camera_y() const noexcept { return m_cam_y; }

	/// **Arranca y registra** el mundo en el `App`: siembra el config, liga la cámara, registra la
	/// capa de scroll y la pasada de sprites. El juego puede escribir el arte (`sprite_words()`) y
	/// dar de alta visuales/actores **después**.
	/// \tparam AppT tipo de la fachada `App` (se deduce).
	/// \param app aplicación ya configurada con memoria y display declarado.
	/// \return `false` si la capa o la pasada no caben en el `App`.
	template <class AppT>
	[[nodiscard]] bool begin(AppT& app) noexcept {
		m_config.sprites_armed = true; // el mundo siempre publica sus placements de sprite
		m_scene.set_config(m_config);
		m_scene.track_camera(&m_cam_x, &m_cam_y);
		m_scene.sync_camera();
		if (!app.add_scroll_layer(m_layer, LayerRole::Background, LayerPlacement {})) {
			return false;
		}
		if (!app.add_sprite_pass(m_pass)) {
			return false;
		}
		return true;
	}

	/// Igual que `begin(App&)`, pero siembra el config desde un **plan de escena** DPF
	/// (`Background` con scroll + `Foreground`/canvas). Es el camino declarativo canónico de la
	/// Caverna; devuelve `false` si el plan no es DPF o la escena no cabe.
	/// \tparam AppT tipo de la fachada `App` (se deduce).
	/// \param app aplicación ya configurada.
	/// \param plan plan de dos capas con estrategia DPF.
	/// \return `false` si el plan no encaja o el arranque falla.
	template <class AppT>
	[[nodiscard]] bool begin(AppT& app, const ScenePlan<2u>& plan) noexcept {
		if (!apply_dpf_plan(m_config, plan)) {
			return false;
		}
		return begin(app);
	}

	/// Palabras del bloque DATA de sprites (Chip) que el juego rellena en el setup. Válido
	/// **después** de `begin` (la escena reserva el bloque al arrancar la capa).
	[[nodiscard]] eng::Span<eng::u16> sprite_words() noexcept {
		const auto words = m_scene.sprites().sprite_words();
		return eng::Span<eng::u16> {words.data(), words.size()};
	}

	/// Registra un **visual** (contenido reutilizable: hoja/geometría/frames).
	[[nodiscard]] VisualId add_visual(const eng::graphics::Visual& visual) noexcept {
		return m_director.add_visual(visual);
	}

	/// Da de alta un actor (Sprite HW, BOB o CPU según su `SpriteHint`). Pide una emisión
	/// completa: el canal nuevo se publica sin depender de que el juego lo recuerde.
	[[nodiscard]] SpriteId add_actor(const SpriteDesc& desc) noexcept {
		const SpriteId id = m_director.add(desc);
		if (id.valid()) {
			m_pass.request_emit();
		}
		return id;
	}

	/// Da de baja un actor y pide la emisión que libera su canal/BOB.
	[[nodiscard]] bool remove_actor(SpriteId id) noexcept {
		const bool removed = m_director.remove(id);
		if (removed) {
			m_pass.request_emit();
		}
		return removed;
	}

	/// Mueve un actor (coordenadas de pantalla). El camino rápido `refresh_positions` se encarga
	/// de actualizar POS/CTL sin reemitir la estructura.
	[[nodiscard]] bool move_actor(SpriteId id, eng::s16 x, eng::s16 y) noexcept {
		return m_director.set_position(id, x, y);
	}

	/// Avanza animaciones de los actores `ticks` ticks de juego (1 = un frame lógico). El arte se
	/// puede desacoplar del movimiento (p. ej. tick cada 8 frames).
	void advance_animations(eng::u16 ticks = 1u) noexcept { m_director.tick(ticks); }

	/// Aplica el perfil de animación de actores al presupuesto del director.
	/// \param budget perfil de ticks/DATA/BOB del juego.
	void set_animation_budget(const eng::ActorAnimationBudget& budget) noexcept {
		m_animation_budget = budget;
		auto sprite_budget = m_director.budget();
		sprite_budget.max_bob_jobs = budget.max_bob_jobs;
		sprite_budget.max_sprite_data_updates = budget.max_sprite_data_updates;
		m_director.set_budget(sprite_budget);
	}
	[[nodiscard]] const eng::ActorAnimationBudget& animation_budget() const noexcept {
		return m_animation_budget;
	}

	/// Último reporte de materialización del director (válido tras el primer frame). Incluye
	/// sprites HW/BOB/CPU, canales, reuso, palabras de Blitter/Copper y avisos de presupuesto.
	[[nodiscard]] const scene::SpriteLoadReport& report() const noexcept {
		return m_pass.last_report();
	}

private:
	Scene m_scene {};
	Layer m_layer;
	Director m_director {};
	Pass m_pass;
	Config m_config {};
	eng::ActorAnimationBudget m_animation_budget {};
	eng::s32 m_cam_x = 0;
	eng::s32 m_cam_y = 0;
};

} // namespace eng::scene
