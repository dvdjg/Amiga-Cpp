# VALIDACIÓN - 217 file mapbundle stream

## Carga y algoritmo

- `prestart()` valida `DH1:map.bundle` con `LevelFile<8192>` y lee `DH1:pages.bin` (307.200 B) repartidos entre los 4 slots Chip y `g_staging`; HOST-528/527 cubren `LevelFile` y `PaletteFile`; HOST-507/515 cubren el desalojo LRU, la sincronización caché lógica/slots, la recarga y las métricas (`requested_pages`, `completed_pages`, `bytes_completed`, `evictions`, `last_evicted`).
- Ventana de prefetch: bandas visibles + banda de guarda en la dirección de avance, con wrap toroidal (la guarda del anillo puede pedir la banda 0 al acercarse al borde derecho). `PageSwapSource` intercambia staging y slot víctima en slices de 4096 B/frame con bucle u32 desenrollado; las páginas visibles se pinean y `update_window()` llama a `TilePageSlots::touch` una vez por banda (PagedLayerView ya no toca el LRU en cada lectura de tile, que dominaba el coste en 68000).
- Build release y ejecución con `run-demo --config A500_release --sequence-frames 24 --sequence-interval-ms 150` -> `ok`.

## Secuencia, visión y pase C

- Secuencia de 24 frames en `out/run/217_file_mapbundle_stream/A500_release/sequence/`; `src/VISION.md` regenerado con prompt canónico (`vision-final.mjs --frames 8`).
- Pase C (`ollama-desc.mjs` sobre frames 0,7,12,16,20,23) contra `src/INTENT.md`: «No hay huecos, columnas placeholder, bandas repetidas, rayas verticales, basura o cortes en los bordes. El desplazamiento horizontal es continuo.»
- Inspección directa: frames F390/F450/F460 revisados; sin franja de placeholder en el borde derecho; paisaje coherente con casas, árboles, agua, camino y flores; HUD con contadores crecientes (`miss=7..11`, `evict=7..11`, `pages=6..10`, `KB=360..600`).

## Medidas

- `node tools/debug/measure-fps.mjs 217_file_mapbundle_stream A500_release --json`: **41,97 fps emulados / 41,94 host**, **169.018 ciclos/frame**, **1,191 campos/frame**, 850 frames en 20,3 s, `detail=0x21761616` (22 recargas/desalojos, 22 páginas completadas ≈ 1320 KB transferidos durante la medida), `stable:true`. Mejora desde los 32,97 fps de la versión con `touch` por tile.
- **Excepción de presupuesto documentada:** 6 planos EHB a 320x256 con scroll Xlimited bidireccional a 2 px/frame + streaming de páginas con swap RAM→Chip no sostiene 50 fps; queda por encima del suelo de 25 fps de las demos intrínsecamente cargantes. El motivo es el coste del scroll de 6 planos y del swap cooperativo; no se alteró la telemetría ni la cadencia.
- Próximo objetivo de rendimiento si se quiere 50 fps: sustituir el swap por copia Blitter asíncrona o reducir el coste del scroll antes de subir la velocidad; no se afirma 50 fps.
