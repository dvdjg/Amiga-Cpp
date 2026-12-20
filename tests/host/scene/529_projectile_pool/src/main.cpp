// ============================================================================
// Test HOST-529: ProjectilePool (pool fijo, vida y patrones por tabla).
// ============================================================================
#include <cstdio>

#include <eng/scene/projectile_pool.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) { std::printf("[FAIL] %s\n", what); ++g_fail; }
}

template <class S>
void test_scalar(const char* label) {
	eng::scene::ProjectilePool<S, 3u> pool;
	check(pool.capacity() == 3u && pool.active_count() == 0u, label);
	const auto a = pool.spawn(S(10), S(20), S(2), S(-1), 3u, 1u, 4u);
	const auto b = pool.spawn(S(0), S(0), S(0), S(1), 1u, 2u, 0u);
	const auto c = pool.spawn(S(5), S(5), S(-1), S(0), 2u, 1u, 0u);
	check(a != pool.kNoSlot && b != pool.kNoSlot && c != pool.kNoSlot, label);
	check(pool.active_count() == 3u, label);
	check(pool.spawn(S(0), S(0), S(0), S(0), 1u) == pool.kNoSlot, label);
	check(pool.spawn(S(0), S(0), S(0), S(0), 0u) == pool.kNoSlot, label);
	check(pool.step() == 1u, label);
	check(pool.active_count() == 2u && !pool.active(b), label);
	check(pool.at(a).x == S(12) && pool.at(a).y == S(19) && pool.at(a).life == 2u, label);
	check(pool.at(a).owner == 1u && pool.at(a).kind == 4u, label);
	check(pool.release(a) && !pool.release(a) && pool.active_count() == 1u, label);
	const auto d = pool.spawn(S(1), S(2), S(0), S(0), 4u);
	check(d != pool.kNoSlot && pool.active_count() == 2u, label);
	check(pool.step() == 1u && pool.active_count() == 1u, label);
	check(pool.step() == 0u && pool.active_count() == 1u, label);
	check(pool.step() == 0u && pool.active_count() == 1u, label);
	check(pool.step() == 1u && pool.active_count() == 0u, label);
	pool.clear();
	check(pool.active_count() == 0u, label);

	const S dirs[4] = {S(-1), S(0), S(1), S(0)};
	eng::scene::ProjectilePool<S, 2u> fan;
	check(eng::scene::emit_fan(fan, S(4), S(5), dirs, 4u, 2u, 0u, 1u) == 2u, label);
	check(fan.active_count() == 2u && fan.at(0).vx == S(-1) && fan.at(1).vx == S(1), label);
}
} // namespace

int main() {
	std::printf("== HOST-529 projectile_pool ==\n");
	test_scalar<eng::s16>("s16");
	test_scalar<float>("float");
	if (g_fail != 0) { std::printf("%d fallo(s)\n", g_fail); return 1; }
	std::printf("OK: ProjectilePool (capacidad, vida, release, recarga y patrones) validado.\n");
	return 0;
}
