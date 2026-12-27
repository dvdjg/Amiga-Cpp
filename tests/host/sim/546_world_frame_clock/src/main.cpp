// ============================================================================
// Test HOST-546: reloj de frame unico de SimWorldCore
// ============================================================================
//
// Valida `engine/include/eng/sim/world_core.hpp`: `tick_realized` es el unico
// dueno del reloj de frame; `tick_abstract` ya no incrementa `m_frame`. El patron
// normal `tick_realized` + `tick_abstract` por frame avanza `frame()` una sola vez.
// `begin_frame()` existe para bucles que solo usan el plano abstracto.
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/sim/546_world_frame_clock

#include <cstdio>

#include <eng/core/math/random.hpp>
#include <eng/sim/world.hpp>

namespace {

using namespace eng::sim;

unsigned g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

using World = SimWorld<SimTraits, 8, 4, 4, 8>;

void test_single_frame_per_pair() {
	World w;
	const EntityId a = w.spawn(1u, 0u, 0u, 10, 10);
	(void)w.spawn(2u, 0u, 0u, 20, 20);
	w.realize_room(0u, 1u);
	check(w.find(a).valid(), "criatura creada");
	eng::Xoroshiro64pp rng {7u, 9u};

	check(w.frame() == 0u, "frame inicial 0");
	for (eng::u16 i = 1u; i <= 3u; ++i) {
		w.tick_realized(rng);
		w.tick_abstract(rng);
		check(w.frame() == i, "tick_realized + tick_abstract = un frame");
	}
}

void test_abstract_only_and_begin_frame() {
	World w;
	(void)w.spawn(1u, 0u, 0u, 0, 0);
	eng::Xoroshiro64pp rng {3u, 5u};
	// El tick abstracto solo no avanza el reloj: el dueño es begin_frame/tick_realized.
	w.tick_abstract(rng);
	w.tick_abstract(rng);
	check(w.frame() == 0u, "tick_abstract no incrementa el reloj");
	w.begin_frame();
	check(w.frame() == 1u, "begin_frame incrementa una vez");
	w.begin_frame();
	check(w.frame() == 2u, "begin_frame repetido avanza una por llamada");
}

} // namespace

int main() {
	std::printf("SimWorld frame clock:\n");
	test_single_frame_per_pair();
	test_abstract_only_and_begin_frame();
	if (g_fail == 0u) {
		std::printf("OK: un solo incremento de frame por tick_realized + tick_abstract\n");
		return 0;
	}
	std::printf("FALLOS: %u\n", g_fail);
	return 1;
}
