// Contrato v1.1: pool fijo de proyectiles D (`eng::Projectiles`) sin heap.
#include <cstdio>

#include <eng/api/game_api.hpp>

int main() {
	int failures = 0;
	auto check = [&](bool ok, const char* msg) {
		if (!ok) {
			++failures;
			std::printf("  [FAIL] %s\n", msg);
		}
	};
	eng::Projectiles shots {};
	check(shots.active_count() == 0u, "pool vacio");
	check(shots.capacity() == 32u, "capacidad fija 32");
	const eng::u16 s0 = shots.spawn(100, 80, -4, 0, 10u, 1u, 2u);
	check(s0 != eng::Projectiles::kNoSlot, "spawn devuelve slot");
	check(shots.active(s0), "slot activo");
	check(shots.active_count() == 1u, "cuenta 1 activo");
	check(shots.at(s0).x == 100 && shots.at(s0).y == 80 && shots.at(s0).vx == -4 &&
		      shots.at(s0).vy == 0 && shots.at(s0).life == 10u &&
		      shots.at(s0).owner == 1u && shots.at(s0).kind == 2u,
	      "campos del proyectil");
	(void)shots.step();
	check(shots.at(s0).x == 96 && shots.at(s0).life == 9u, "step mueve y descuenta vida");
	check(shots.release(s0), "release libera");
	check(!shots.active(s0) && shots.active_count() == 0u, "slot liberado");
	for (eng::u16 i = 0u; i < shots.capacity(); ++i) {
		check(shots.spawn(0, 0, 1, 0, 3u) != eng::Projectiles::kNoSlot, "llenar pool");
	}
	check(shots.spawn(0, 0, 1, 0, 3u) == eng::Projectiles::kNoSlot, "pool lleno rechaza");
	shots.clear();
	check(shots.active_count() == 0u, "clear vacia");
	if (failures == 0) {
		std::printf("OK: contrato v1.1 proyectiles validados.\n");
	}
	return failures == 0 ? 0 : 1;
}
