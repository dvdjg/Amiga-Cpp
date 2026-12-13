# Assets de 215

`atlas_bank.dat`, `atlas_tiles.dat` y `atlas_palette.dat` son blobs big-endian usados por `src/assets.manifest.json` (`kind:"tilemap"`). Para esta demo se copian del atlas de Caverna; el contrato que se valida es el de `Assets`/`TileScroll`, no el arte concreto.

Regeneración del header:

```bash
node tools/assets/gen-manifest.mjs demos/techniques/amiga/playfield/215_asset_tilemap_scroll/src/assets.manifest.json
```
