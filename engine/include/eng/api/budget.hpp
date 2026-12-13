#pragma once

/// \file budget_policy.hpp
/// Política **pura** de degradación por presupuesto para juegos: decide qué
/// animaciones/partículas decorativas se mantienen cuando el frame está tight.
/// No conoce registros, sprites ni hardware; el juego la aplica a sus capas.

#include <eng/core/types/types.hpp>

namespace eng {

/// Qué elementos decorativos se pueden congelar al entrar en `budget_tight`.
struct BudgetDegradePolicy {
	bool freeze_animation = true; ///< congela animación de enemigos/actores decorativos
	bool freeze_bob = true;       ///< congela el bob/offset decorativo, no la lógica
	bool disable_particles = true;///< deja de emitir y retira partículas decorativas
};

/// Estado resuelto para un frame; los campos a `true` significan **mantener**.
struct BudgetDegradeState {
	bool animate = true;
	bool bob = true;
	bool particles = true;
};

/// Perfil presupuestario de animación de actores: cadencia de ticks, tope de
/// actualizaciones de DATA de sprite y de jobs BOB por frame.
struct ActorAnimationBudget {
	u16 update_every_frames = 1u; ///< 1 = cada frame; 8 = arte cada 8 ticks
	u16 ticks_per_update = 1u;    ///< ticks de juego por actualización
	u16 max_sprite_data_updates = 8u; ///< DATA de sprites que se pueden refrescar
	u16 max_bob_jobs = 8u;       ///< jobs BOB decorativos por frame
	bool freeze_when_tight = true;
};

/// Estado resuelto de la animación de actores para un frame.
struct ActorAnimationState {
	bool update = true;
	u16 ticks = 1u;
	u16 sprite_data_budget = 0u;
	u16 bob_budget = 0u;
};

/// \param tight el frame supera el presupuesto.
/// \param frame número de frame lógico.
/// \param budget perfil configurable.
/// \return si toca avanzar y con qué ticks/topes.
[[nodiscard]] constexpr ActorAnimationState actor_animation_state(bool tight, u32 frame,
						 const ActorAnimationBudget& budget) noexcept {
	if (tight && budget.freeze_when_tight) {
		return ActorAnimationState {.update = false, .ticks = 0u, .sprite_data_budget = 0u, .bob_budget = 0u};
	}
	const bool due = budget.update_every_frames == 0u ||
			 (frame % budget.update_every_frames) == 0u;
	const u16 ticks = due ? budget.ticks_per_update : u16 {0u};
	return ActorAnimationState {due, ticks, budget.max_sprite_data_updates, budget.max_bob_jobs};
}

/// \param tight el informe de frame ha superado el presupuesto.
/// \param policy política configurable del juego.
/// \return qué elementos decorativos siguen activos este frame.
[[nodiscard]] constexpr BudgetDegradeState budget_degrade(bool tight,
							  const BudgetDegradePolicy& policy) noexcept {
	if (!tight) return {};
	return BudgetDegradeState {
		.animate = !policy.freeze_animation,
		.bob = !policy.freeze_bob,
		.particles = !policy.disable_particles,
	};
}

} // namespace eng
