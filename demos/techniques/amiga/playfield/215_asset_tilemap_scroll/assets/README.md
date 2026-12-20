# Assets de 215

`atlas_bank.dat`, `atlas_tiles.dat` y `atlas_palette.dat` son blobs big-endian propios de esta demo, generados por `tools/assets/gen-215-atlas.mjs` (a partir del terreno compartido `tools/assets/demo-terrain.mjs`) y registrados por `src/assets.manifest.json` (`kind:"tilemap"`). No se copian blobs de otro juego.

Regeneración:

```bash
node tools/assets/gen-215-atlas.mjs
node tools/assets/gen-manifest.mjs demos/techniques/amiga/playfield/215_asset_tilemap_scroll/src/assets.manifest.json
```
