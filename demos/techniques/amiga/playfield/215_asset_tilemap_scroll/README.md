# 215 - tilemap de asset con `TileScroll`

Consumidor A500 mínimo del camino `assets.manifest.json` (`kind:"tilemap"`) + `Assets`:

- `asset_scroll::register_assets(app.game_assets())` registra banco, ids y paleta;
- `app.load<TilemapView>("terrain")` resuelve el asset;
- `eng::TileScroll` liga ese `TilemapView` y `App` conduce la capa;
- el juego solo avanza la cámara, sin `INCBIN` ni `MapBundle`.

```bash
node tools/assets/gen-215-atlas.mjs
node tools/assets/gen-manifest.mjs demos/techniques/amiga/playfield/215_asset_tilemap_scroll/src/assets.manifest.json
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/215_asset_tilemap_scroll --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/215_asset_tilemap_scroll --config A500_release
```

Los blobs son propios de esta demo, generados por `tools/assets/gen-215-atlas.mjs` con el mismo terreno coherente de `tools/assets/demo-terrain.mjs` que usa la 216 (hierba, camino, casa, lago con orilla, árboles, arbustos y flores). El objetivo es demostrar el contrato de asset; no sustituye a la Caverna como vertical slice.
