// ============================================================================
// Test HOST-533: ShooterSession (composición de pool, cola, oleadas, mejoras y score).
// ============================================================================
#include <cstdio>

#include <eng/scene/shooter_session.hpp>

namespace {
int g_fail = 0;
void check(bool ok, const char* what) {
	if (!ok) { std::printf("[FAIL] %s\n", what); ++g_fail; }
}
} // namespace

int main() {
	std::printf("== HOST-533 shooter_session ==\n");
	eng::scene::ShooterSession<eng::s16, 16u, 4u, 4u> s;
	const eng::scene::WaveDef waves[] = {{2u, 1u, 2u, 0u, 1u}};
	check(s.configure_waves({waves, 1u}), "configure_waves");
	check(s.speed_up.activate(1u) == 1u && s.weapon_up.activate(2u) == 2u && s.shield_up.activate(1u) == 1u,
	      "mejoras activas");
	check(s.request_emit(eng::scene::ShotRequest {eng::scene::ShotPattern::Spread3, 10, 20, 4, 5u, 0u, 1u, 0u}),
	      "request_emit");
	check(s.flush_requests() == 1u && s.shots.active_count() == 3u, "flush");
	eng::u16 spawns = 0u;
	check(s.step(2u, [&](const eng::scene::WaveSpawn& e) { (void)e; ++spawns; }) == 1u && spawns == 1u,
	      "oleada en tick 2");
	const auto slot = s.shots.spawn(1, 2, 0, 0, 9u, 0u, 0u);
	check(slot != s.shots.kNoSlot && s.hit_projectile(slot, 25u) && s.score.score() == 25u, "impacto y score");
	check(!s.hit_projectile(slot, 25u), "no doble impacto");
	check(s.finish_run() == 25u && s.score.score() == 0u && s.score.high() == 25u, "fin de partida");
	if (g_fail != 0) { std::printf("%d fallo(s)\n", g_fail); return 1; }
	std::printf("OK: ShooterSession (pool, cola, oleadas, mejoras y marcador) validado.\n");
	return 0;
}
