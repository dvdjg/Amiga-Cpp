#pragma once

/// \file bitmap_stage.hpp
/// **Escenario bitmap plano dirigido por el planner** (`eng::playfield::BitmapStage<Backend>`):
/// fachada de juego para un mundo bitmap de 2 planos (o N) con cámara acotada y HUD overlay.
/// Envuelve `FlatScrollLayer` (compositor Copper de doble buffer + `FlatScrollPlayfield` +
/// `HudStrip`) y aplica el `ScenePlan`: sólo acepta la estrategia `Single` (una capa a banda
/// completa) y toma viewport/planos/paleta del `ScrollPlan` de esa capa. El juego no nombra
/// `FlatScrollLayer` ni el compositor.
///
/// ```cpp
/// eng::BitmapStage<Backend> stage;
/// stage.config().world_w = 640; ...
/// ScenePlan<2u> plan {}; plan.add(LayerRole::Background, {}, layer_scroll);
/// if (!stage.begin(app, plan)) fallo;
/// ```

#include <eng/core/types/types.hpp>
#include <eng/field/flat_scroll_layer.hpp>
#include <eng/scene/plan.hpp>

namespace eng::playfield {

/// Fachada de escenario bitmap plano + HUD (ver cabecera del fichero).
/// \tparam Backend backend concreto del `App`.
template <class Backend>
class BitmapStage {
public:
	using Layer = FlatScrollLayer<Backend>;

	[[nodiscard]] FlatScrollLayerConfig& config() noexcept { return m_layer.config(); }
	[[nodiscard]] const FlatScrollLayerConfig& config() const noexcept { return m_layer.config(); }
	/// Configuración editable del HUD del escenario (franja/overlay de sprites).
	/// \return referencia a `FlatScrollHudConfig` del motor.
	[[nodiscard]] FlatScrollHudConfig& hud_config() noexcept { return m_layer.hud_config(); }
	/// Configuración del HUD del escenario en modo solo lectura.
	/// \return referencia constante a `FlatScrollHudConfig` del motor.
	[[nodiscard]] const FlatScrollHudConfig& hud_config() const noexcept {
		return m_layer.hud_config();
	}
	[[nodiscard]] FlatScrollPlayfield& field() noexcept { return m_layer.field(); }
	[[nodiscard]] const FlatScrollPlayfield& field() const noexcept { return m_layer.field(); }
	[[nodiscard]] eng::hud::HudStrip& hud() noexcept { return m_layer.hud(); }
	[[nodiscard]] const eng::hud::HudStrip& hud() const noexcept { return m_layer.hud(); }
	[[nodiscard]] bool hud_bound() const noexcept { return m_layer.hud_bound(); }
	[[nodiscard]] bool ready() const noexcept { return m_layer.ready(); }

	/// Escape documentado para casos avanzados (contadores, plan de sprites).
	[[nodiscard]] Layer& layer() noexcept { return m_layer; }
	[[nodiscard]] const Layer& layer() const noexcept { return m_layer; }

	/// **Aplica el plan y arranca** el escenario en el `App`: valida estrategia `Single`, toma
	/// viewport/planos/paleta de la capa `Background` y registra la capa (el `App` hace begin y
	/// takeover). `false` si el plan no es `Single` o no cabe.
	/// \tparam AppT fachada `App` (se deduce).
	/// \tparam MaxLayers capacidad del plan.
	/// \param app aplicación ya configurada.
	/// \param plan plan de escena con una única capa a banda completa.
	/// \return `false` si la estrategia no es `Single`, la colocación es una banda o el arranque falla.
	template <class AppT, eng::u16 MaxLayers>
	[[nodiscard]] bool begin(AppT& app, const eng::scene::ScenePlan<MaxLayers>& plan) noexcept {
		if (plan.strategy() != eng::scene::SceneStrategy::Single || plan.count() != 1u) {
			return false;
		}
		const eng::scene::LayerPlan& layer = plan.layer(0);
		if (layer.placement.band()) {
			return false;
		}
		const ScrollPlan& sp = layer.scroll;
		FlatScrollLayerConfig& cfg = m_layer.config();
		if (sp.viewport_w != 0u) cfg.view_w = sp.viewport_w;
		if (sp.viewport_h != 0u) cfg.view_h = sp.viewport_h;
		if (sp.planes != 0u) cfg.planes = sp.planes;
		if (!sp.tilemap.palette.empty()) cfg.palette = sp.tilemap.palette;
		return app.add_scroll_layer(m_layer);
	}

	/// Fija la cámara (px de mundo); el campo la satura a sus límites (`FlatScrollPlayfield`).
	void set_camera(eng::s32 x, eng::s32 y = 0) noexcept { m_layer.set_camera(x, y); }
	/// Publica los placements HW del frame en la capa.
	void set_sprite_placements(eng::Span<const eng::graphics::HwSpritePlacement> placements) noexcept {
		m_layer.set_sprite_placements(placements);
	}
	[[nodiscard]] eng::scene::ActorEmitContext sprite_context() const noexcept {
		return m_layer.sprite_context();
	}
	void attach_sprite_plan(eng::graphics::FramePlan& plan) noexcept {
		m_layer.attach_sprite_plan(plan);
	}
	[[nodiscard]] eng::Ref<const eng::graphics::FramePlan> attached_sprite_plan() const noexcept {
		return m_layer.attached_sprite_plan();
	}
	[[nodiscard]] eng::u32 debug_patch_hits() const noexcept {
		return m_layer.debug_patch_hits();
	}
	[[nodiscard]] eng::u32 debug_full_emits() const noexcept {
		return m_layer.debug_full_emits();
	}

private:
	Layer m_layer {};
};

} // namespace eng::playfield
