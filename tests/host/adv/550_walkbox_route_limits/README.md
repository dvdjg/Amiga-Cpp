# HOST-550 - walkbox_route_limits

Test de regresión de `engine/include/eng/adv/navigation.hpp` (`walkbox_route` y `line_clear`).

## Qué valida

- Ruta válida de 70 cajas encadenadas (antes `chain[64]` hacía fallar la ruta): la cadena se reconstruye invirtiendo `scratch.prev` in-place, sin límite oculto.
- `out` demasiado pequeño devuelve 0 explícito en vez de truncar waypoints.
- Ruta de un solo punto (inicio y fin en la misma caja) con `out.size() == 1` devuelve 1 (antes se rechazaba con `out.size() < 2`).
- `line_clear`: con escalar entero ya interpola de verdad (`i/n` en `s32`, antes en `s16` solo probaba los extremos); un hueco que cae en la muestra central se detecta. Se documenta el muestreo: un hueco de 3 px entre muestras se salta con 8 intervalos (`true`) y se detecta con 200 (`false`).

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/adv/550_walkbox_route_limits
```
