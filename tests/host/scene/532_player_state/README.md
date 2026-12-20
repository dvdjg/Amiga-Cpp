# HOST-532 - `TimedUpgrade` y `ScoreBoard`

Test host de `engine/include/eng/scene/player_state.hpp`: mejoras por nivel con duración en ticks o permanentes (`activate`, `level_up`, `step`, `clear`, tope `MaxLevel`) y marcador con récord local (`add`, `commit`, `load_high`, `reset`).

```bash
bash tools/run-host-tests.sh tests/host/scene/532_player_state
```
