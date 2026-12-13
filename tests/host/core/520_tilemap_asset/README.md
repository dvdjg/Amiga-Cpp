# HOST-520: asset de tilemap en `eng::Assets`

## Qué cubre

Valida el contrato mínimo de `Assets::add_tilemap` / `tilemap` sin WinUAE:

- copia el banco de tiles, los ids de mapa y la paleta a Chip;
- conserva `cols`/`rows` y el `bank_stride_words`;
- `tile_at` resuelve con la geometría del asset;
- rechaza un nombre duplicado.

## Ejecución

```bash
bash tools/run-host-tests.sh tests/host/core/520_tilemap_asset
```

Salida esperada: `OK: asset de tilemap copiado y ligable.`

## Alcance

No valida aún el manifiesto (`kind:"tilemap"`) ni el pipeline que genera banco/mapa; cubre la puerta de dominio que consume `TileScroll::set_tilemap`.
