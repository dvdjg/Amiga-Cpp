// ============================================================================
// Test HOST-547: `manhattan` y `abs_s16` en los limites de s16
// ============================================================================
//
// Valida `engine/include/eng/sim/types.hpp`: la distancia Manhattan calcula las
// diferencias en 32 bits (antes restaba en s16 y desbordaba) y satura el
// resultado a `u16` (0xffff); `abs_s16(-32768)` devuelve 32768 sin UB.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/sim/547_manhattan_bounds

#include <cstdio>

#include <eng/sim/types.hpp>

namespace {

using namespace eng::sim;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

void test_normal() {
	check(manhattan(0, 0, 0, 0) == 0u, "distancia 0");
	check(manhattan(0, 0, 3, 4) == 7u, "distancia normal");
	check(manhattan(-5, 2, 5, -2) == 14u, "distancia con signos");
	check(manhattan(32767, 0, 0, 0) == 32767u, "extremo positivo");
}

void test_limits() {
	// Diferencia maxima 65535: cabe exacta en u16.
	check(manhattan(-32768, 0, 32767, 0) == 65535u, "diferencia maxima = 65535");
	// Antes `ax-bx` se casteaba a s16: -65535 -> 1, devolvia 1 en vez de 65535.
	check(manhattan(32767, 0, -32768, 0) == 65535u, "diferencia maxima invertida");
	check(manhattan(0, 32767, 0, -32768) == 65535u, "diferencia maxima en Y");
	// Suma 131070 > u16: se satura a 0xffff.
	check(manhattan(-32768, -32768, 32767, 32767) == 65535u, "suma grande satura a u16");
	check(abs_s16(-32768) == 32768u, "abs_s16(-32768) = 32768");
	check(abs_s16(-1) == 1u && abs_s16(0) == 0u && abs_s16(32767) == 32767u, "abs_s16 normal");
}

} // namespace

int main() {
	std::printf("Sim manhattan bounds:\n");
	test_normal();
	test_limits();
	if (g_fail == 0u) {
		std::printf("OK: manhattan/abs_s16 en limites sin desbordar\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
