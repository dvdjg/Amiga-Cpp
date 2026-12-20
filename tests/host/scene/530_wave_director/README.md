# HOST-530 - `WaveDirector` (oleadas por tabla)

Test host de `engine/include/eng/scene/wave_director.hpp`: `eng::scene::WaveDirector<MaxWaves>` emite eventos `WaveSpawn` según `start_tick`, `interval_ticks` y `count`, pone al día ticks saltados, no reemite al terminar y se reinicia con `reset()`. Cubre intervalo 0, oleadas vacías y rechazo de tablas mayores que la capacidad.

```bash
bash tools/run-host-tests.sh tests/host/scene/530_wave_director
```
