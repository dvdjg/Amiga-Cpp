# HOST-529 - `ProjectilePool` (pool fijo de proyectiles y patrones)

Test host de `engine/include/eng/scene/projectile_pool.hpp`: `eng::scene::ProjectilePool<S, Capacity>` con reserva/reciclaje de slots, vida por ticks, movimiento, `release`, rechazo al llenarse y emisión de patrones por tabla (`emit_directions`/`emit_fan`). Se instancia con `s16` y `float` para verificar que no fija el escalar.

```bash
bash tools/run-host-tests.sh tests/host/scene/529_projectile_pool
```
