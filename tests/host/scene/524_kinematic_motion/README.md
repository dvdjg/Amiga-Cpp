# HOST-524 — `KinematicBody`, `ActionBuffer`, `FrameTimer`

Test host de las piezas reutilizables: `engine/include/eng/scene/kinematic.hpp` (`move_kinematic`/`probe_contact`), `engine/include/eng/core/util/action_buffer.hpp` y `frame_timer.hpp`. Cubre movimiento diagonal libre, pared, suelo, contactos, buffer de acciones, temporizador, `playfield::TileBoxQuery` (16 y 32 px, límites y celdas) y una receta de plataformas compuesta en el consumidor (caída, salto, coyote, buffer y pared), sin primitivas específicas de género.

```bash
bash tools/run-host-tests.sh tests/host/scene/524_kinematic_motion
```
