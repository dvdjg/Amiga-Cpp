// ============================================================================
// Test HOST-532: TimedUpgrade y ScoreBoard.
// ============================================================================
#include <cstdio>

#include <eng/scene/player_state.hpp>

namespace {
int g_fail = 0;
void check_impl(bool ok, const char* what, const char* expr) {
	if (!ok) { std::printf("[FAIL] %s: %s\n", what, expr); ++g_fail; }
}
#define check(cond, what) check_impl((cond), (what), #cond)
} // namespace

int main() {
	std::printf("== HOST-532 player_state ==\n");
	eng::scene::TimedUpgrade<3u, 2u> timed;
	check(!timed.active() && timed.level() == 0u, "timed inicial");
	check(timed.activate(2u) == 2u && timed.remaining() == 2u, "activate nivel 2");
	check(timed.step() && timed.level() == 2u && timed.remaining() == 1u, "primer tick");
	check(!timed.step() && timed.level() == 0u && !timed.active(), "expira");
	check(timed.level_up() == 1u && timed.active(), "level_up desde 0");
	check(timed.activate(9u) == 3u && timed.remaining() == 2u, "recorta a MaxLevel");
	timed.clear();
	check(!timed.active() && timed.remaining() == 0u, "clear");

	eng::scene::TimedUpgrade<2u, 0u> permanent;
	check(permanent.activate(1u) == 1u && permanent.step() && permanent.active(), "permanente");
	check(permanent.level_up() == 2u && permanent.level_up() == 2u, "permanente tope");

	eng::scene::ScoreBoard score;
	check(score.add(100u) == 100u && score.score() == 100u && score.high() == 0u, "add");
	check(score.commit() == 100u && score.score() == 0u && score.high() == 100u, "commit");
	check(score.add(50u) == 50u && score.commit() == 100u, "no baja el récord");
	check(score.load_high(250u) == 250u && score.load_high(10u) == 250u, "load_high");
	score.reset();
	check(score.score() == 0u && score.high() == 250u, "reset conserva récord");
	if (g_fail != 0) { std::printf("%d fallo(s)\n", g_fail); return 1; }
	std::printf("OK: TimedUpgrade y ScoreBoard validados.\n");
	return 0;
}
