#pragma once

/// \file xlimited_scroll_layer.hpp
/// **Adapta una `XlimitedScene` a `ScrollLayer<Backend>`** (`eng::playfield::XlimitedScrollLayer`)
/// para que el `App` la arranque y conduce por el mismo contrato que el camino de tiras, **sin
/// `void*` ni punteros a función**. `Scene` es el tipo concreto de la escena (lleva su `Map` y su
/// `Profile`); `Backend`, el del `App`.
///
/// El juego declara el adaptador (típicamente como miembro, junto a la escena) y lo registra:
///
/// ```cpp
/// playfield::XlimitedScene<kScroll, MapView, Profile> scene;
/// playfield::XlimitedScrollLayer<decltype(scene), eng::amiga::AmigaBackend> layer {scene};
/// // en init(App&):
/// scene.set_config(config);
/// scene.track_camera(&cam_x, &cam_y);
/// app.add_scroll_layer(layer);
/// ```

#include <eng/field/scroll_layer.hpp>
#include <eng/field/scroll_plan.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {

/// **Siembra la parte común** de una `XlimitedSceneConfigT` desde un `ScrollPlan` (geometría +
/// paleta). Lo **específico del corcóscru** (`map`/`map2`, `fg_row_fn`/`bg_row_fn`, DPF, HUD,
/// `path`) lo fija el juego aparte. Es el vocabulario común con el camino de tiras (§7(e) de
/// `ROADMAP_GAME_API`).
template <class MapT>
constexpr void apply_scroll_plan(XlimitedSceneConfigT<MapT>& cfg, const ScrollPlan& plan) noexcept {
	cfg.viewport_w = plan.viewport_w;
	cfg.viewport_h = plan.viewport_h;
	cfg.tile_width = plan.tile_w;
	cfg.tile_height = plan.tile_h;
	cfg.planes = plan.planes;
	if (plan.display_height != 0u) {
		cfg.display_height = plan.display_height;
	}
	if (plan.tilemap.palette.size() != 0u) {
		cfg.palette = plan.tilemap.palette;
	}
	cfg.parallax_plane = plan.parallax_plane; // RoboCod: plano de fondo con offset propio
	cfg.parallax_div = plan.parallax_div;
}

/// Adaptador `XlimitedScene` → `ScrollLayer<Backend>` (ver doc del fichero).
template <class Scene, class Backend>
class XlimitedScrollLayer final : public ScrollLayer<Backend> {
public:
	explicit XlimitedScrollLayer(Scene& scene) noexcept : m_scene(scene) {}

	/// **Modo compuesto por el `App`** (*compose-only*): la capa **no** compone ni toma el display;
	/// solo avanza su scroll. El `App` deriva el `RasterLayout` (`scene_layout`, con `band_view`) y
	/// lo materializa (`present_layout`), de modo que **posee la composición** (split-screen/DPF de
	/// varias capas). Por defecto la capa es **autónoma** (compone y toma el display ella misma).
	/// \param on  `true` = la capa **no** compone ni toma el display (lo hace el `App`).
	void set_compose_only(bool on) noexcept { m_compose_only = on; }
	[[nodiscard]] bool compose_only() const noexcept { return m_compose_only; }

	/// Arranca la escena: `begin` (reserva en Chip) → cámara inicial → `fill` → `compose` → `takeover`.
	[[nodiscard]] bool begin(MemoryManager& memory, Backend& backend) noexcept override {
		if (!m_scene.begin(memory, m_scene.config())) return false;
		m_scene.bg().set_camera(0, 0); // posición inicial del scroll antes de pintar el anillo
		// El plan de `fill` es de un solo uso (no se guarda en el objeto): así el presenter no
		// carga ~50 KB de `FramePlan` permanente y puede vivir en RAM CPU del juego.
		graphics::FramePlan plan {};
		if (!m_scene.fill(backend, plan)) return false;
		if (!m_compose_only) {
			if (!m_scene.compose()) return false;
			m_scene.takeover(backend);
		}
		return true;
	}

	/// Conduce un frame: si es *compose-only*, **solo avanza** el scroll (el `App` compone); si no,
	/// `update`+blit+`compose`+`install` (autónoma).
	void frame(Backend& backend) noexcept override {
		if (m_compose_only) {
			(void)m_scene.advance_layer(backend);
			return;
		}
		m_scene.frame_from_source(backend);
	}

	/// Vistas de banda de la escena: 2 si hay DPF (PF1 + PF2), 1 si no. PF1 = `bg()` (delante);
	/// PF2 = el **lienzo FG** si el DPF es `fg_canvas`, si no el segundo campo `fg()`.
	[[nodiscard]] eng::u8 band_view_count() const noexcept override {
		return m_scene.config().dpf.enabled ? 2u : 1u;
	}
	[[nodiscard]] PlayfieldHardwareView band_view(eng::u8 i) const noexcept override {
		if (i == 0u) {
			return m_scene.bg().hardware_view();
		}
		return m_scene.config().dpf.fg_canvas ? m_scene.canvas_fg().hardware_view()
						      : m_scene.fg().hardware_view();
	}

private:
	Scene& m_scene;
	bool m_compose_only = false;
};

} // namespace eng::playfield
