# HOST-545 - navmesh_wide_cross

Test de regresión de `engine/include/eng/ai/navigation/navmesh_lite.hpp` (`NavCrossWide`).

## Qué valida

- `NavCrossWide::op` calcula las diferencias en `s32`: con `a=(30000,0)`, `b=(-30000,0)`, `p=(0,10)` la cruz exacta es `-600000` (la versión que rebajaba las diferencias a `s16` devolvía `+55360`).
- Resultados que exceden `s32` (`±3.6e9`) se saturan a `±2147483647` conservando el signo; el navmesh solo usa el signo.
- `NavMesh<s16, ..., NavCrossWide>` clasifica un polígono grande de ±30000 (centro, interior y fuera) y encuentra un camino dentro de él.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/ai/545_navmesh_wide_cross
```
