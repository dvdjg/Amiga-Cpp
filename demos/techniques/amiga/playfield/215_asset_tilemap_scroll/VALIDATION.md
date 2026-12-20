# VALIDACIÓN - 215 asset tilemap scroll

## Assets y render

- Assets regenerados con `node tools/assets/gen-215-atlas.mjs` a partir de `tools/assets/demo-terrain.mjs` (mismo terreno coherente de la 216): `atlas_bank.dat` 3072 B, `atlas_tiles.dat` 16384 B, `atlas_palette.dat` 64 B; `assets.manifest.hpp` sincronizado con `gen-manifest.mjs` y sin cambios.
- Build release y ejecución con `run-demo --config A500_release --sequence-frames 8 --sequence-interval-ms 80`: READY y `ok`.
- `src/VISION.md` regenerado con el prompt canónico (`vision-final.mjs`, 5 frames) sobre la secuencia nueva.

## Inspección visual directa

- Captura `out/tmp/215.png` abierta y revisada: paisaje coherente con hierba, camino de tierra horizontal, árboles, arbustos y flores; sin patrón de rayas ni franja corrupta en la fila inferior (el `StripComposer` emite ahora `DIWSTOP` de 208 líneas, HOST-245).
- La secuencia de la 215 (y `src/VISION.md`) muestra además la casa y el lago en otra fase del scroll; ambos usan el mismo generador que la 216, cuyo pase C en `VALIDATION.md` confirma presencia y coherencia de todos los elementos.

## Medidas

- `node tools/debug/measure-fps.mjs 215_asset_tilemap_scroll A500_release --json`: **49,92 fps emulados / 49,87 fps host**, **142102 ciclos/frame**, **1,002 campos/frame**, cuantización 1 campo/frame, `detail=0x2150000`.
