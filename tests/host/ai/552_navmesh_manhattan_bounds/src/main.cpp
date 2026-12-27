// ============================================================================
// Test HOST-552: NavMesh::manhattan / abs_s con s16 en los extremos
// ============================================================================
//
// Valida que `NavMesh<S>::manhattan` no reste en `s16` (donde 30000 - (-30000)
// desborda) y que la suma se satura a `u16`; `abs_s(-32768)` satura a 32767 en
// lugar de quedar negativo. `NavMesh<s32>` conserva su camino genérico.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/ai/552_navmesh_manhattan_bounds

#include <cstdio>

#include <eng/ai/navigation/navmesh_lite.hpp>

namespace {

using eng::s16;
using eng::s32;
using eng::u16;
using eng::ai::NavCrossWide;
using eng::ai::NavPoint;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

constexpr NavPoint<s16> P16(s16 x, s16 y) { return NavPoint<s16> {x, y}; }
constexpr NavPoint<s32> P32(s32 x, s32 y) { return NavPoint<s32> {x, y}; }

void test_s16_manhattan() {
	using Mesh = eng::ai::NavMesh<s16, 4u, 4u, 4u, NavCrossWide>;
	check(Mesh::manhattan(P16(0, 0), P16(0, 0)) == 0u, "origen consigo mismo = 0");
	check(Mesh::manhattan(P16(100, 100), P16(96, 104)) == 8u, "diferencia pequena exacta");
	check(Mesh::manhattan(P16(-10, 5), P16(10, 0)) == 25u, "diferencia con signos opuestos");
	check(Mesh::manhattan(P16(32767, 0), P16(-32768, 0)) == 0xffffu,
	      "diferencia 65535 satura a 0xffff");
	check(Mesh::manhattan(P16(30000, 0), P16(-30000, 0)) == 60000u,
	      "diferencia 60000 da 60000 exacto (antes desbordaba s16 a 5536)");
	check(Mesh::manhattan(P16(-32768, -32768), P16(32767, 32767)) == 0xffffu,
	      "suma 131070 satura a 0xffff");
	check(Mesh::manhattan(P16(30000, -30000), P16(-30000, 30000)) == 0xffffu,
	      "ambos ejes grandes saturan");
}

void test_s16_abs() {
	using Mesh = eng::ai::NavMesh<s16, 4u, 4u, 4u, NavCrossWide>;
	check(Mesh::abs_s(static_cast<s16>(-1234)) == 1234, "abs(-1234)");
	check(Mesh::abs_s(static_cast<s16>(0)) == 0, "abs(0)");
	check(Mesh::abs_s(static_cast<s16>(-32768)) == 32767,
	      "abs(-32768) satura a 32767 y no queda negativo");
}

void test_s32_generic() {
	using Mesh = eng::ai::NavMesh<s32, 4u, 4u, 4u>;
	check(Mesh::manhattan(P32(0, 0), P32(3, 4)) == 7u, "s32 exacto");
	check(Mesh::manhattan(P32(30000, -30000), P32(-30000, 30000)) == 0xffffu,
	      "s32 suma grande satura a 0xffff");
}

} // namespace

int main() {
	test_s16_manhattan();
	test_s16_abs();
	test_s32_generic();
	if (g_fail == 0) {
		std::printf("OK: NavMesh::manhattan/abs_s con s16 grandes saturan sin desbordar\n");
	}
	return g_fail == 0 ? 0 : 1;
}
