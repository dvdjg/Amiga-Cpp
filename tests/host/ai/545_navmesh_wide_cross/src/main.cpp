// ============================================================================
// Test HOST-545: NavCrossWide con coordenadas s16 grandes (sin desbordar)
// ============================================================================
//
// Valida `engine/include/eng/ai/navigation/navmesh_lite.hpp`:
//   - `NavCrossWide::op` calcula las diferencias en `s32` (no las rebaja a `s16`)
//     y conserva el signo/exactitud con coordenadas ±30000, donde `NavCross2<s16>`
//     y la version que hacia `(s16)(b.x-a.x)` desbordaban;
//   - resultados que exceden `s32` se saturan conservando el signo (el contrato de
//     la politica es el signo para el navmesh, y el valor exacto mientras quepa);
//   - un `NavMesh<s16, ..., NavCrossWide>` real clasifica puntos en un poligono
//     grande (borde e interior) sin invertir el signo del cruz.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/ai/545_navmesh_wide_cross

#include <cstdio>

#include <eng/ai/navigation/navmesh_lite.hpp>

namespace {

using eng::s16;
using eng::s32;
using eng::u16;
using eng::u8;
using eng::usize;
using eng::ai::NavCrossWide;
using eng::ai::NavPoint;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

constexpr NavPoint<s16> P(s16 x, s16 y) { return NavPoint<s16> {x, y}; }

void test_exact_small() {
	// (10,0) x (0,10) = 100.
	check(NavCrossWide::op(P(0, 0), P(10, 0), P(0, 10)) == 100, "cruz exacta pequena");
	check(NavCrossWide::op(P(0, 0), P(10, 0), P(0, -10)) == -100, "cruz negativa pequena");
	check(NavCrossWide::op(P(0, 0), P(10, 0), P(5, 0)) == 0, "punto colineal -> 0");
	check(NavCrossWide::op(P(30000, 0), P(-30000, 0), P(0, 10)) == -600000,
	      "diferencias de 60000 no se rebajan a s16");
}

void test_large_signs() {
	// a=(30000,30000), b=(-30000,-30000), p=(30000,-30000):
	// (b-a)=(-60000,-60000), (p-a)=(0,-60000) -> cruz = 3.600.000.000 > s32_max.
	const s32 big_pos = NavCrossWide::op(P(30000, 30000), P(-30000, -30000), P(30000, -30000));
	check(big_pos > 0, "cruz > s32_max conserva signo positivo");
	check(big_pos == 2147483647, "cruz > s32_max satura a s32_max");
	const s32 big_neg = NavCrossWide::op(P(30000, 30000), P(-30000, -30000), P(-30000, 30000));
	check(big_neg < 0, "cruz < -s32_max conserva signo negativo");
	check(big_neg == -2147483647, "cruz < -s32_max satura a -s32_max");

	// El caso que la implementacion anterior (cast de diferencias a s16) invertia:
	// abx=-60000 -> 5536, apy=10 -> +55360 cuando la cruz real es -600000.
	check(NavCrossWide::op(P(30000, 0), P(-30000, 0), P(0, 10)) < 0,
	      "signo correcto con diferencia -60000 (antiguo positivo)");
}

void test_mesh_large_polygon() {
	using Mesh = eng::ai::NavMesh<s16, 4, 4, 4, NavCrossWide>;
	Mesh mesh;
	const NavPoint<s16> verts[4] = {P(-30000, -30000), P(30000, -30000), P(30000, 30000),
					P(-30000, 30000)};
	const u16 poly = mesh.add_polygon(eng::Span<const NavPoint<s16>> {verts});
	check(poly == 0u, "poligono grande admitido");
	check(mesh.contains(poly, P(0, 0)), "centro dentro del poligono grande");
	check(mesh.contains(poly, P(29999, 29999)), "punto interior cerca del borde");
	check(!mesh.contains(poly, P(30001, 0)), "punto fuera con x=30001");

	u16 g[4] {};
	s16 came[4] {};
	u8 closed[4] {};
	NavPoint<s16> path[4] {};
	check(mesh.find_path(P(0, 0), P(29999, 29999), eng::Span<u16> {g}, eng::Span<s16> {came},
			     eng::Span<u8> {closed}, eng::Span<NavPoint<s16>> {path}) == 1u,
	      "find_path dentro del poligono grande");
}

} // namespace

int main() {
	std::printf("NavMesh wide cross (s16 grande):\n");
	test_exact_small();
	test_large_signs();
	test_mesh_large_polygon();
	if (g_fail == 0u) {
		std::printf("OK: NavCrossWide sin desbordar en diferencias s16 grandes\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
