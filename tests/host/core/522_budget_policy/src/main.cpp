// ============================================================================
// Test HOST-522: política pura de degradación por presupuesto.
// ============================================================================

#include <cstdio>

#include <eng/api/budget.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}
} // namespace

int main() {
	using eng::BudgetDegradePolicy;
	using eng::budget_degrade;

	const auto normal = budget_degrade(false, BudgetDegradePolicy {});
	check(normal.animate && normal.bob && normal.particles, "sin tight todo activo");

	const auto tight = budget_degrade(true, BudgetDegradePolicy {});
	check(!tight.animate && !tight.bob && !tight.particles, "tight congela/desactiva todo");

	BudgetDegradePolicy allow_particles {};
	allow_particles.freeze_animation = false;
	allow_particles.freeze_bob = false;
	allow_particles.disable_particles = false;
	const auto open = budget_degrade(true, allow_particles);
	check(open.animate && open.bob && open.particles, "política permite decoración");

	BudgetDegradePolicy only_bob_off {};
	only_bob_off.freeze_animation = false;
	only_bob_off.disable_particles = false;
	const auto partial = budget_degrade(true, only_bob_off);
	check(partial.animate && !partial.bob && partial.particles, "degradación parcial");

	const auto anim_due = eng::actor_animation_state(true, 8u, eng::ActorAnimationBudget {});
	check(!anim_due.update && anim_due.ticks == 0u, "animacion congelada bajo tight");
	eng::ActorAnimationBudget anim_budget {};
	anim_budget.update_every_frames = 8u;
	anim_budget.ticks_per_update = 8u;
	const auto anim_wait = eng::actor_animation_state(false, 7u, anim_budget);
	const auto anim_now = eng::actor_animation_state(false, 8u, anim_budget);
	check(!anim_wait.update && anim_now.update && anim_now.ticks == 8u,
	      "perfil de animacion cada 8 frames");

	if (g_fail == 0) std::printf("OK: BudgetPolicy resuelve degradación explícita.\n");
	return g_fail == 0 ? 0 : 1;
}
