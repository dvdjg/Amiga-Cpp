# Demo 216: tilemap de fichero con `TilemapFile`

Consumidor A500 que carga un tilemap top-down de 3 planos desde `DH1:` con `eng::TilemapFile<3072, 16384>`: banco de 32 tiles, celdas `256x32` y paleta de 8 colores. El terreno se genera con `tools/assets/gen-216-terrain.mjs` (hierba, camino, lago con orilla, casa, árboles, flores y arbustos); no copia blobs de la demo 215.

`TilemapFile` abre banco y celdas, reparte los `FileDone` entre sus dos `FileBuffer` y entrega un `TilemapView` que se liga a `eng::TileScroll`. `App` conduce la capa; el juego solo avanza la cámara X a 2 px/frame.

## Preparar y ejecutar

```bash
bash demos/techniques/amiga/playfield/216_file_tilemap_scroll/prepare.sh
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --config A500_release
```

El `prepare.sh` ejecuta `tools/assets/gen-216-terrain.mjs`, deja banco y celdas en `out/assets/playfield-216/` y los publica en `DH1:terrain.bank` y `DH1:terrain.ids` de la ejecución.

## Nota de integración con `App`

`App::start()` toma el display y apaga las IRQ del sistema antes de llamar al `init` del juego. Por eso el `main` construye `App` a mano y bombea `TilemapFile` antes de `App::start()`: la E/S de AmigaDOS debe completarse mientras el sistema sigue vivo. Dentro de `init` la vista ya está lista y se liga a `TileScroll`; no hay E/S pendiente en `update`. El camino para cargar sin bloquear el frame con display propio queda como deuda de G0.1.

## Búsqueda previa

La demo compone la fachada `eng::TilemapFile`, `eng::TileScroll` y `eng::res::FileBuffer`; no usa `FramePlan`, Copper, registros ni blitter a bajo nivel. El compositor de tiras corrige además su `DIWSTOP` para viewports de 208 líneas (`eng::playfield::strip_diwstop_for_viewport`, HOST-245).
