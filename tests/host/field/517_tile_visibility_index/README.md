# HOST-517: índice espacial incremental de celdas animadas

Valida `TileVisibilityIndex`: buckets por tile, actualización de una franja al cruzar un tile, refresco de `ring_y` en movimientos sub-tile, comparación contra un barrido completo y wrap en ambos ejes.

```bash
bash tools/run-host-tests.sh tests/host/field/517_tile_visibility_index
```

Salida esperada: `HOST-517 OK: índice incremental, buckets y wrap.`
