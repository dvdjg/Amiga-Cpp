// ============================================================================
// Test HOST-530: WaveDirector (oleadas por tabla, intervalos y reset).
// ============================================================================
#include <cstdio>

#include <eng/scene/wave_director.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) { std::printf("[FAIL] %s\n", what); ++g_fail; }
}
} // namespace

int main() {
	std::printf("== HOST-530 wave_director ==\n");
	const eng::scene::WaveDef defs[] = {
		{10u, 5u, 3u, 1u, 2u},
		{0u, 0u, 2u, 0u, 1u},
		{20u, 1u, 0u, 0u, 0u},
	};
	eng::scene::WaveDirector<4u> director;
	check(director.configure({defs, 3u}), "configure");
	check(director.wave_count() == 3u && !director.finished(), "estado inicial");
	eng::scene::WaveSpawn events[8] {};
	eng::u16 count = 0u;
	auto collect = [&](const eng::scene::WaveSpawn& e) {
		if (count < 8u) events[count] = e;
		++count;
	};
	check(director.advance(0u, collect) == 1u, "emite item 0 de oleada 1 en tick 0");
	check(events[0].wave == 1u && events[0].item == 0u, "item 0 de oleada 1");
	count = 0u;
	check(director.advance(1u, collect) == 1u && events[0].item == 1u, "intervalo 0 tratado como 1");
	check(director.advance(4u, collect) == 0u, "sin eventos antes de tick 10");
	count = 0u;
	check(director.advance(10u, collect) == 1u && events[0].wave == 0u && events[0].item == 0u,
	      "primer item de oleada 0");
	count = 0u;
	check(director.advance(20u, collect) == 2u, "ponerse al día: items 1 y 2 de oleada 0");
	check(events[0].pattern == 1u && events[0].kind == 2u && events[1].item == 2u, "metadatos de oleada");
	check(director.emitted() == 5u && director.finished(), "todas las oleadas terminadas");
	check(director.emitted_in_wave(0u) == 3u && director.emitted_in_wave(9u) == 0u, "contadores por oleada");
	count = 0u;
	check(director.advance(100u, collect) == 0u, "no reemite tras terminar");
	director.reset();
	check(director.emitted() == 0u && !director.finished(), "reset");
	count = 0u;
	check(director.advance(0u, collect) == 1u, "reset reemite oleada 1");
	eng::scene::WaveDirector<1u> small;
	check(!small.configure({defs, 3u}) && small.wave_count() == 0u, "rechaza tabla mayor que MaxWaves");
	check(small.configure({}) && small.finished(), "tabla vacía queda terminada");
	if (g_fail != 0) { std::printf("%d fallo(s)\n", g_fail); return 1; }
	std::printf("OK: WaveDirector (tabla, intervalos, catch-up, reset y límites) validado.\n");
	return 0;
}
