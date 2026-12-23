#pragma once

/// \file dpf_plan.hpp
/// **Estrategia `Dpf`** del planner (`ROADMAP_GAME_API.md` §7): siembra la parte **común** —geometría
/// (viewport/tiles/planos), paleta y **roles** (BG detrás / FG delante)— de una
/// `XlimitedSceneConfigT` a partir de un `ScenePlan` con estrategia `Dpf`.
///
/// El **contenido por field** (mapa, banco de tiles, row-fns) lo aporta el juego: hoy los dos motores
/// usan **formatos de banco distintos** (tiras: contiguo `[tile][line][plane]`; corcóscru: X-Limited
/// interleaved), así que unificarlos es trabajo pendiente. Esta etapa fija el **vocabulario** (los
/// roles y la geometría del DPF) sobre el mecanismo que ya existe (`XlimitedDualConfig`).

#include <eng/field/xlimited_scene.hpp>
#include <eng/scene/plan.hpp>

namespace eng::scene {

/// **Aplica un `ScenePlan` de estrategia `Dpf`** a una config de Xlimited: exige BG + FG a banda
/// completa, toma la geometría/paleta del **BG** y marca el campo delantero (`foreground_is_pf2`).
/// `false` si la estrategia no es `Dpf` o faltan los roles. El mapa/banco por field queda al juego.
/// \tparam MapT tipo de mapa consultado
/// \tparam MaxLayers número máximo de capas
template <class MapT, eng::u16 MaxLayers>
[[nodiscard]] bool apply_dpf_plan(eng::playfield::XlimitedSceneConfigT<MapT>& cfg,
				  const ScenePlan<MaxLayers>& plan) noexcept {
	if (plan.strategy() != SceneStrategy::Dpf) {
		return false;
	}
	constexpr eng::u16 kNone = 0xffffu;
	eng::u16 bg = kNone;
	eng::u16 fg = kNone;
	for (eng::u16 i = 0u; i < plan.count(); ++i) {
		const LayerRole role = plan.layer(i).role;
		if (role == LayerRole::Background) {
			bg = i;
		} else if (role == LayerRole::Foreground) {
			fg = i;
		}
	}
	if (bg == kNone || fg == kNone) {
		return false;
	}
	const eng::playfield::ScrollPlan& g = plan.layer(bg).scroll;
	cfg.viewport_w = g.viewport_w;
	cfg.viewport_h = g.viewport_h;
	cfg.tile_width = g.tile_w;
	cfg.tile_height = g.tile_h;
	cfg.planes = g.planes;
	if (g.display_height != 0u) {
		cfg.display_height = g.display_height;
	}
	if (g.tilemap.palette.size() != 0u) {
		cfg.palette = g.tilemap.palette;
	}
	cfg.dpf.enabled = true;
	// El FG puede ser un **campo de scroll** o un **lienzo estático** (`fg_canvas`: solo dibuja
	// objetos). El rol lo dicen el `content` (lienzo) y la colocación (`field == PF2` → el FG se
	// materializa en el PF2 del DPF; si no, en PF1).
	cfg.dpf.fg_canvas = plan.layer(fg).content == LayerContent::Canvas;
	cfg.dpf.foreground_is_pf2 = plan.layer(fg).placement.field == 2u;
	return true;
}

/// **Planner de escena para tilemap/DPF** (`ROADMAP_GAME_API.md` §7): elige la estrategia
/// a partir del `ScenePlan` y siembra la `XlimitedSceneConfigT`:
///   - `Dpf` (BG+FG a banda completa): delega en `apply_dpf_plan` (`dpf.enabled = true`);
///   - `Single` (una capa a banda completa): siembra geometría/paleta de esa capa en un solo
///     campo (`dpf.enabled = false`);
///   - `Bands`/`Unsupported`: `false` (escape a `eng::playfield`/demos de técnica).
/// El contenido (mapa, banco, row-fns) lo aporta el juego en `config()` después.
/// \tparam MapT tipo de mapa consultado.
/// \tparam MaxLayers capacidad del plan.
/// \param cfg config que se siembra (se modifica).
/// \param plan plan de escena cuyas capas deciden la estrategia.
/// \return `false` si la estrategia no es `Single`/`Dpf` o faltan roles/geometría.
template <class MapT, eng::u16 MaxLayers>
[[nodiscard]] bool apply_scene_plan(eng::playfield::XlimitedSceneConfigT<MapT>& cfg,
				    const ScenePlan<MaxLayers>& plan) noexcept {
	const SceneStrategy strategy = plan.strategy();
	if (strategy == SceneStrategy::Dpf) {
		return apply_dpf_plan(cfg, plan);
	}
	if (strategy != SceneStrategy::Single || plan.count() != 1u) {
		return false;
	}
	const LayerPlan& layer = plan.layer(0);
	if (layer.placement.band()) {
		return false;
	}
	const eng::playfield::ScrollPlan& g = layer.scroll;
	cfg.viewport_w = g.viewport_w;
	cfg.viewport_h = g.viewport_h;
	cfg.tile_width = g.tile_w;
	cfg.tile_height = g.tile_h;
	cfg.planes = g.planes;
	if (g.display_height != 0u) {
		cfg.display_height = g.display_height;
	}
	if (g.tilemap.palette.size() != 0u) {
		cfg.palette = g.tilemap.palette;
	}
	cfg.dpf.enabled = false;
	cfg.dpf.fg_canvas = false;
	cfg.dpf.foreground_is_pf2 = false;
	return true;
}

} // namespace eng::scene
