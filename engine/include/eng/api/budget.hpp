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
