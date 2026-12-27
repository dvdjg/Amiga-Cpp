# HOST-547 - manhattan_bounds

Test de regresión de `engine/include/eng/sim/types.hpp`: `manhattan` y `abs_s16` en los límites de `s16`.

## Qué valida

- `manhattan(-32768, 0, 32767, 0) == 65535` (antes `ax-bx` se casteaba a `s16` y devolvía 1).
- Diferencias máximas en X/Y y suma de 131070 saturada a `u16` (`0xffff`).
- `abs_s16(-32768) == 32768` sin desbordar el `int` de 16 bits de m68k.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/sim/547_manhattan_bounds
```
