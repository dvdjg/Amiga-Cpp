#pragma once

/// \file neogeo/effect_caps.hpp
/// **Perfil portable de Neo Geo** para el resolvedor de intenciones de display (F8 del
/// `ROADMAP_DISPLAY_PORTABLE`): LSPC con fix layer + sprites y paletas por línea mediante
/// interrupciones; **sin framebuffer** (la escena es lista de tiles/sprites/CRAM). El juego D
/// declara las mismas intenciones portables que en Amiga.

#include <eng/api/game_api_types.hpp>

namespace eng::platform::neogeo {

/// Capacidades declaradas por el backend Neo Geo (LSPC fix layer + sprites + paleta por línea).
inline constexpr EffectCaps kEffectCaps {
	.palette_patch = true,     ///< escritura de paleta/CRAM en IRQ.
	.palette_scanline = true,  ///< cambios de paleta por línea (IRQ/raster).
	.hardware_scroll = true,   ///< scroll de fix layer/sprites por registros LSPC.
	.framebuffer = false,      ///< sin framebuffer lineal: fix layer + sprites.
};

/// Layers libres por defecto para `SplitPlayfield`: la fix layer puede llevar la capa de fondo.
inline constexpr eng::u8 kFreeSplitPlanes = 1u;

/// **Resuelve una `BackgroundLayer` para Neo Geo**: la fix layer como capa propia
/// (`SplitPlayfield`) cuando hay un layer libre; sin él, `HardwareFineScroll` si es 1:1 y `None`
/// (sin framebuffer) para parallax.
/// \param layer capa de fondo portable declarada por el juego.
/// \param free_planes layers libres del compositor (1 por defecto: fix layer).
/// \return plan resuelto (`SplitPlayfield`, `HardwareFineScroll` o `None`).
[[nodiscard]] constexpr BackgroundPlan resolve(const BackgroundLayer& layer,
					      u8 free_planes = kFreeSplitPlanes) noexcept {
	return resolve_background_layer(layer, kEffectCaps, free_planes);
}

} // namespace eng::platform::neogeo
