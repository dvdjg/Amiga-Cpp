#include <eng/api/game_api.hpp>
#include <eng/platform/amiga/backend.hpp>

// Fixture de test para H2: incluye un header prohibido y debe hacer fallar el checker.
int fixture_blocked() { return 1; }
