#pragma once

/// \file megadrive/effect_caps.hpp
/// **Perfil portable de Mega Drive** para el resolvedor de intenciones de display (F8 del
/// `ROADMAP_DISPLAY_PORTABLE`): el VDP tiene planos de tiles A/B con scroll hardware, CRAM con
/// cambios por HBlank/línea y sprites; no hay framebuffer lineal que la CPU pueda reescribir. La
/// intención D (`BackgroundLayer`/`BackgroundGradient`/`FrameEffects`) no cambia.

#include <eng/api/game_api_types.hpp>

namespace eng::platform::megadrive {

/// Capacidades declaradas por el backend Mega Drive (VDP planos A/B + sprites + CRAM).
inline constexpr EffectCaps kEffectCaps {
	.palette_patch = true,     ///< escritura de CRAM por VBlank/HBlank.
	.palette_scanline = true,  ///< cambios de paleta por línea (HBlank/DMA).
	.hardware_scroll = true,   ///< scroll de planos A/B del VDP.
	.framebuffer = false,      ///< sin framebuffer lineal: escena de tiles/sprites.
};

/// Layers libres por defecto para `SplitPlayfield`: el plano B del VDP puede llevar la capa de
/// fondo mientras el A lleva el primer plano.
inline constexpr eng::u8 kFreeSplitPlanes = 1u;

/// **Resuelve una `BackgroundLayer` para Mega Drive**: con un plano libre usa `SplitPlayfield`
/// (capa en plano VDP propio); sin plano libre, scroll hardware si es 1:1 (`HardwareFineScroll`)
/// y `None` (sin fallback CPU: no hay framebuffer) para parallax.
/// \param layer capa de fondo portable declarada por el juego.
/// \param free_planes planos/layers libres del compositor (1 por defecto: plano B del VDP).
/// \return plan resuelto (`SplitPlayfield`, `HardwareFineScroll` o `None`).
[[nodiscard]] constexpr BackgroundPlan resolve(const BackgroundLayer& layer,
					      u8 free_planes = kFreeSplitPlanes) noexcept {
	return resolve_background_layer(layer, kEffectCaps, free_planes);
}

} // namespace eng::platform::megadrive
