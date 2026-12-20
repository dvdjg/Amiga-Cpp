// ============================================================================
// Test HOST-531: ShotPattern (single/spread/ring/spiral por tabla Q8).
// ============================================================================
#include <cstdio>

#include <eng/scene/shot_pattern.hpp>

namespace {
int g_fail = 0;
void check_impl(bool ok, const char* what, const char* expr) {
	if (!ok) { std::printf("[FAIL] %s: %s\n", what, expr); ++g_fail; }
}
#define check(cond, what) check_impl((cond), (what), #cond)

template <class S>
void test_scalar(const char* label) {
	eng::scene::ProjectilePool<S, 16u> pool;
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Single, S(10), S(20), 4, 30u, 1u, 2u, 0u) == 1u, label);
	check(pool.at(0).vx == S(4) && pool.at(0).vy == S(0) && pool.at(0).life == 30u, label);
	pool.clear();
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Spread3, S(0), S(0), 4, 10u, 0u, 0u, 4u) == 3u, label);
	check(pool.active_count() == 3u, label);
	check(pool.at(0).vx == S(1) && pool.at(0).vy == S(3), label);
	check(pool.at(1).vx == S(0) && pool.at(1).vy == S(4), label);
	check(pool.at(2).vx == S(-1) && pool.at(2).vy == S(3), label);
	pool.clear();
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Spread5, S(0), S(0), 8, 10u) == 5u, label);
	check(pool.active_count() == 5u, label);
	pool.clear();
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Ring8, S(0), S(0), 4, 10u) == 8u, label);
	check(pool.at(0).vx == S(4) && pool.at(1).vx == S(2) && pool.at(1).vy == S(2), label);
	check(pool.at(4).vx == S(-4) && pool.at(4).vy == S(0), label);
	pool.clear();
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Ring16, S(0), S(0), 4, 10u) == 16u, label);
	check(pool.active_count() == 16u, label);
	pool.clear();
	check(eng::scene::emit_pattern(pool, eng::scene::ShotPattern::Spiral, S(0), S(0), 4, 10u, 0u, 0u, 2u) == 2u, label);
	check(pool.at(0).vx == S(2) && pool.at(0).vy == S(2), label);
	check(pool.at(1).vx == S(-2) && pool.at(1).vy == S(-2), label);
	eng::scene::ProjectilePool<S, 4u> small;
	check(eng::scene::emit_pattern(small, eng::scene::ShotPattern::Ring16, S(0), S(0), 4, 10u) == 4u, label);
	check(small.active_count() == 4u, label);

	check(eng::scene::shot_aim_index(S(0), S(10)) == 4u, label);
	check(eng::scene::shot_aim_index(S(10), S(0)) == 0u, label);
	check(eng::scene::shot_aim_index(S(-10), S(0)) == 8u, label);
	check(eng::scene::shot_aim_index(S(0), S(0)) == 0u, label);
	eng::scene::ProjectilePool<S, 4u> aimed;
	check(eng::scene::emit_aimed(aimed, eng::scene::ShotPattern::Single, S(0), S(0), S(0), S(10), 4, 10u) == 1u, label);
	check(aimed.at(0).vx == S(0) && aimed.at(0).vy == S(4), label);

	eng::scene::ShotRequestQueue<2u> queue;
	eng::scene::ProjectilePool<S, 8u> target;
	check(queue.request_emit(eng::scene::ShotRequest {eng::scene::ShotPattern::Spread3, 1, 2, 4, 10u, 0u, 1u, 0u}), label);
	check(queue.request_emit(eng::scene::ShotRequest {eng::scene::ShotPattern::Spread5, 3, 4, 4, 10u, 0u, 1u, 0u}), label);
	check(!queue.request_emit(eng::scene::ShotRequest {}), label);
	check(queue.flush(target) == 2u && target.active_count() == 8u && queue.pending() == 0u, label);
	check(queue.request_emit(eng::scene::ShotRequest {eng::scene::ShotPattern::Ring16, 0, 0, 4, 10u, 0u, 0u, 0u}), label);
	check(queue.flush(target) == 0u && queue.pending() == 1u, label);
	queue.clear();
	check(queue.pending() == 0u, label);
}
} // namespace

int main() {
	std::printf("== HOST-531 shot_pattern ==\n");
	test_scalar<eng::s16>("s16");
	test_scalar<float>("float");
	if (g_fail != 0) { std::printf("%d fallo(s)\n", g_fail); return 1; }
	std::printf("OK: ShotPattern (single, spread, ring y spiral por tabla) validado.\n");
	return 0;
}
