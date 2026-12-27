# HOST-556 - collision_resolve

Helpers de colisión de juego en `eng::Collision`: solape por eje y vector mínimo de separación (AABB).

## Qué valida

- `overlap_x`/`overlap_y` devuelven píxeles de solape (0 si no se tocan o solo comparten borde).
- `Collision::resolve(moving, solid)` devuelve el eje de menor penetración, signo hacia el lado más cercano (`dx`/`dy`) y `hit()==false` sin solape.
- `prefer = Axis::X`/`Axis::Y` fuerza el eje cuando ambos solapan; en empate sin preferencia elige `Y`.
- Tras aplicar el desplazamiento, las cajas dejan de solaparse (incluido 1 px de solape y cajas contenidas).

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/556_collision_resolve
```

## Referencia

`engine/include/eng/api/game_api_types.hpp` (`Collision::overlap_x/overlap_y/resolve`), `docs/engine/architecture/GAME_API_V1_SPEC.md` §6.
