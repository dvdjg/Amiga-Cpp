# HOST-531 - `ShotPattern` (patrones de disparo por tabla Q8)

Test host de `engine/include/eng/scene/shot_pattern.hpp`: `emit_pattern` sobre `ProjectilePool` para `Single`, `Spread3`, `Spread5`, `Ring8`, `Ring16` y `Spiral`, con tabla de 16 direcciones Q8 y conversión vía `scalar_traits<S>::from_int`. Se instancia con `s16` y `float`; cubre velocidades resultantes y truncado cuando el pool se llena.

```bash
bash tools/run-host-tests.sh tests/host/scene/531_shot_pattern
```
