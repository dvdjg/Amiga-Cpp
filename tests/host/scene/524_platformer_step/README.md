# HOST-524 — `PlatformerBody` / `step_platformer`

Test host de `engine/include/eng/scene/platformer.hpp`: caída y aterrizaje sobre una consulta de sólidos, pared con saturación de `max_walk`, salto, coyote time, buffer de salto al aterrizar y colisión con techo. La consulta de sólidos es un callable del juego (`bool(s32 x, s32 y, u16 w, u16 h)`), sin tilemap ni heap.

```bash
bash tools/run-host-tests.sh tests/host/scene/524_platformer_step
```
