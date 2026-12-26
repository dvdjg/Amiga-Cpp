#pragma once

/// \file atari_st/effect_caps.hpp
/// **Perfil portable de Atari ST** para el resolvedor de intenciones de display (F8 del
/// `ROADMAP_DISPLAY_PORTABLE`): el Shifter tiene planos de bits y scroll hardware de pantalla
/// (registros `Scroll`), sin Copper ni blitter en ST base; la paleta por línea se aproxima por
/// CPU/raster y la copia de capas sin scroll soportado cae a CPU (framebuffer). La capa D
/// (`BackgroundLayer`/`EffectCaps`) es la misma que en Amiga: el juego no cambia.

#include <eng/api/game_api_types.hpp>

namespace eng::platform::atarist {

/// Capacidades declaradas por el backend Atari ST (Shifter 320x200x4, paleta 16 colores,
/// framebuffer lineal, scroll de pantalla hardware; sin Copper ni scroll por capa DPF).
inline constexpr EffectCaps kEffectCaps {
	.palette_patch = true,     ///< cambios de paleta por VBlank/raster CPU.
	.palette_scanline = false, ///< sin Copper: degradados/pulsos por línea se aproximan por bandas.
	.hardware_scroll = true,   ///< scroll fino de pantalla en el Shifter.
	.framebuffer = true,       ///< memoria de pantalla accesible por CPU.
};

/// Planos/layers libres para `SplitPlayfield` en ST: no hay segundo playfield hardware.
inline constexpr eng::u8 kFreeSplitPlanes = 0u;

/// **Resuelve una `BackgroundLayer` para Atari ST**: scroll de pantalla si la capa es 1:1
/// (`HardwareFineScroll`) y copia CPU aproximada para parallax o si no cabe scroll; `None` si la
/// capa no es válida.
/// \param layer capa de fondo portable declarada por el juego.
/// \param free_planes planos/layers libres del compositor (0 en ST: sin DPF).
/// \return plan resuelto (`HardwareFineScroll`, `CpuBlit` aproximado o `None`).
[[nodiscard]] constexpr BackgroundPlan resolve(const BackgroundLayer& layer,
					      u8 free_planes = kFreeSplitPlanes) noexcept {
	return resolve_background_layer(layer, kEffectCaps, free_planes);
}

} // namespace eng::platform::atarist
