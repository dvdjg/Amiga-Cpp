# Demo 216: tilemap de fichero con `TilemapFile`

Consumidor A500 que carga un tilemap top-down de 3 planos desde `DH1:` con `eng::TilemapFile<3072, 16384>` y su paleta con `eng::res::PaletteFile<32>`: banco de 32 tiles, celdas `256x32` y 32 palabras `0x0RGB` (8 colores usados). El terreno se genera con `tools/assets/gen-216-terrain.mjs` (comparte `tools/assets/demo-terrain.mjs` con la 215); no hay paleta compilada en el juego.

`TilemapFile` abre banco y celdas, `PaletteFile` abre la paleta (streams 1, 2 y 3), cada uno filtra su `FileDone` por cookie y entrega un `TilemapView` con `PaletteWords` que se liga a `eng::TileScroll`. `App` conduce la capa; el juego solo avanza la cámara X a 2 px/frame.

## Preparar y ejecutar

```bash
bash demos/techniques/amiga/playfield/216_file_tilemap_scroll/prepare.sh
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --config A500_release
```

El `prepare.sh` ejecuta `tools/assets/gen-216-terrain.mjs`, deja banco, celdas y paleta en `out/assets/playfield-216/` y los publica en `DH1:terrain.bank`, `DH1:terrain.ids` y `DH1:terrain.palette` de la ejecución.

## Nota de integración con `App`

`App::start()` toma el display y apaga las IRQ del sistema antes de llamar al `init` del juego. Por eso la demo usa el hook opcional `prestart()` de `run_demo`: se ejecuta con AmigaDOS vivo, antes del takeover, y bombea `TilemapFile`; dentro de `init` la vista ya está lista y se liga a `TileScroll`, sin E/S pendiente en `update`. El camino para cargar sin bloquear el frame con display propio queda como deuda de G0.1.

## Búsqueda previa

La demo compone la fachada `eng::TilemapFile`, `eng::TileScroll` y `eng::res::FileBuffer`; no usa `FramePlan`, Copper, registros ni blitter a bajo nivel. El compositor de tiras corrige además su `DIWSTOP` para viewports de 208 líneas (`eng::playfield::strip_diwstop_for_viewport`, HOST-245).
