# HOST-552 - navmesh_manhattan_bounds

Regresión de `eng::ai::NavMesh::manhattan` (y `abs_s`) con coordenadas `s16` en los extremos: las diferencias se calculan en `s32` y la suma se satura a `0xffff`, en lugar de restar en `s16` y desbordar.

## Qué valida

- `manhattan` entre `(-32768,-32768)` y `(32767,32767)` satura a `65535` (suma real 131070).
- Diferencias de 60000 en un eje (`30000 - (-30000)`) devuelven 60000 exacto (antes desbordaban a 5536); extremos `32767 - (-32768)=65535` dan `0xffff`; casos pequeños conservan el valor exacto (`4+4=8`, `0`).
- `abs_s(-32768)` satura a `32767` (no queda negativo en `s16`); `abs_s(-1234)=1234`.
- `NavMesh<s32>` mantiene su fórmula y también satura la suma a `u16`, sin regresión.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/ai/552_navmesh_manhattan_bounds
g++ -std=c++23 -pedantic-errors -Iengine/include -fsyntax-only tests/host/ai/552_navmesh_manhattan_bounds/src/main.cpp
```

## Referencia

`engine/include/eng/ai/navigation/navmesh_lite.hpp` (`abs_s`/`manhattan` públicos), `engine/include/eng/sim/types.hpp` (misma corrección en `eng::sim::manhattan`).
