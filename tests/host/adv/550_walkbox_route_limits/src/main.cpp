// ============================================================================
// Test HOST-550: `walkbox_route` sin cadena fija de 64 y ruta de un punto
// ============================================================================
//
// Valida `engine/include/eng/adv/navigation.hpp`:
//   1) `walkbox_route` con 70 cajas encadenadas (antes la cadena fija de 64
//      hacia fallar una ruta valida) y con `out` insuficiente devuelve 0
//      explicitamente en vez de truncar waypoints;
//   2) ruta valida de un punto (inicio y fin en la misma caja) con `out.size()==1`
//      (antes el rechazo `out.size() < 2` la anulaba);
//   3) `line_clear`: muestreo entero arreglado (ya no divide `i/n` en s16, que
//      solo probaba los extremos) y limite documentado del muestreo: un hueco
//      estrecho puede caer entre dos muestras; subir `samples` lo detecta.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/adv/550_walkbox_route_limits

#include <cstdio>

#include <eng/adv/navigation.hpp>

namespace {

using namespace eng::adv;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

using V = eng::math::Vec<2, eng::s16>;

constexpr V vec(int x, int y) {
	return V {{static_cast<eng::s16>(x), static_cast<eng::s16>(y)}};
}

Walkbox<eng::s16> box(int x0, int y0, int x1, int y1) {
	return Walkbox<eng::s16> {vec(x0, y0), vec(x1, y0), vec(x1, y1), vec(x0, y1), 0x0f, 0x00, 255};
}

void test_route_70_boxes() {
	constexpr eng::usize kBoxes = 70u;
	Walkbox<eng::s16> boxes[kBoxes] {};
	for (eng::usize i = 0u; i < kBoxes; ++i) {
		const int x0 = static_cast<int>(i) * 10;
		boxes[i] = box(x0, 0, x0 + 10, 20);
	}
	const eng::Span<const Walkbox<eng::s16>> span {boxes, kBoxes};
	walkbox_dist_t<eng::s16> best[kBoxes] {};
	eng::u16 prev[kBoxes] {};
	eng::u8 state[kBoxes] {};
	const RouteScratch<eng::s16> scratch {{best}, {prev}, {state}};
	V out[kBoxes] {};
	const V from = vec(5, 10);
	const V to = vec(695, 10);

	const eng::usize n = walkbox_route(span, from, to, static_cast<eng::s16>(0), scratch,
					   eng::Span<V> {out});
	check(n > 0u, "ruta con 70 cajas existe");
	check(n <= kBoxes, "ruta no excede las cajas");
	check(out[n - 1u].v[0] == to.v[0] && out[n - 1u].v[1] == to.v[1],
	      "ultimo punto = destino");

	// Out demasiado pequeno para la ruta cruda (70 waypoints): error explicito 0.
	V tiny[3] {};
	walkbox_dist_t<eng::s16> best2[kBoxes] {};
	eng::u16 prev2[kBoxes] {};
	eng::u8 state2[kBoxes] {};
	const RouteScratch<eng::s16> scratch2 {{best2}, {prev2}, {state2}};
	check(walkbox_route(span, from, to, static_cast<eng::s16>(0), scratch2,
			    eng::Span<V> {tiny}) == 0u,
	      "out insuficiente -> 0 explicito");

	// Misma caja: un solo punto y `out.size()==1` debe valer.
	const Walkbox<eng::s16> one_box[1] {box(0, 0, 50, 50)};
	walkbox_dist_t<eng::s16> best1[1] {};
	eng::u16 prev1[1] {};
	eng::u8 state1[1] {};
	const RouteScratch<eng::s16> scratch1 {{best1}, {prev1}, {state1}};
	V one[1] {};
	const eng::usize n1 = walkbox_route(eng::Span<const Walkbox<eng::s16>> {one_box},
					    vec(5, 5), vec(20, 20), static_cast<eng::s16>(0),
					    scratch1, eng::Span<V> {one});
	check(n1 == 1u && one[0].v[0] == 20 && one[0].v[1] == 20,
	      "misma caja con out de 1 punto");
}

void test_line_clear() {
	// Hueco de 3 px en x=49..51 sobre el segmento (0,50)->(100,50). La muestra
	// central (50) cae dentro: con el antiguo `i/n` en s16 solo se probaban
	// (0,50) y (100,50) y se daba por limpio.
	const Walkbox<eng::s16> gap_boxes[2] {box(0, 0, 48, 100), box(52, 0, 200, 100)};
	const eng::Span<const Walkbox<eng::s16>> gap {gap_boxes};
	check(!line_clear(gap, vec(0, 50), vec(100, 50)), "line_clear detecta hueco en muestra central");

	// Limite del muestreo: hueco de 3 px en x=101..103 sobre (0,50)->(200,50).
	// Con 8 intervalos las muestras interiores son 25,50,75,100,125,... y se salta
	// el hueco (comportamiento documentado); con 200 muestras lo detecta.
	const Walkbox<eng::s16> thin_boxes[2] {box(0, 0, 100, 100), box(104, 0, 204, 100)};
	const eng::Span<const Walkbox<eng::s16>> thin {thin_boxes};
	check(line_clear(thin, vec(0, 50), vec(200, 50)),
	      "muestreo por defecto puede saltar un hueco mas fino que el paso (documentado)");
	check(!line_clear(thin, vec(0, 50), vec(200, 50), 200u),
	      "line_clear con muestras densas detecta el hueco fino");
	check(line_clear(thin, vec(0, 50), vec(90, 50)), "segmento enteramente dentro de caja A");
}

} // namespace

int main() {
	std::printf("Adv walkbox_route limites:\n");
	test_route_70_boxes();
	test_line_clear();
	if (g_fail == 0u) {
		std::printf("OK: ruta de 70 cajas, ruta de un punto y line_clear documentado\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
