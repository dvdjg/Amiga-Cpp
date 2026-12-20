# HOST-533 - `ShooterSession` (composición G2.1 sin render)

Test host de `engine/include/eng/scene/shooter_session.hpp`: `ShooterSession<S, MaxShots, MaxWaves, MaxRequests>` compone `ProjectilePool`, `ShotRequestQueue`, `WaveDirector`, `TimedUpgrade` y `ScoreBoard`; valida configuración de oleadas, `request_emit`/`flush`, step con spawns, impacto con puntuación y cierre de partida con récord.

```bash
bash tools/run-host-tests.sh tests/host/scene/533_shooter_session
```
