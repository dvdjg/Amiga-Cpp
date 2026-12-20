# VALIDACIÓN - 216 file tilemap scroll

## Carga desde disco y bootstrap

- `src/main.cpp` usa `run_demo` con `VblankWait::Polling`; el hook `prestart()` ejecuta `PaletteFile<32>` (stream 3) y `TilemapFile` (streams 1 y 2) y bombea `file_pump` mientras AmigaDOS sigue vivo, antes del takeover. En `init` liga `TilemapView` con la paleta decodificada del fichero a `eng::TileScroll`; `update` solo avanza la cámara X a 2 px por frame. No hay paleta compilada en el juego.
- `prepare.sh` ejecuta `tools/assets/gen-216-terrain.mjs`, genera `out/assets/playfield-216/terrain.bank` (3072 bytes), `terrain.ids` (16384 bytes) y `terrain.palette` (64 bytes) y los publica en `DH1:` de `out/run/216_file_tilemap_scroll/A500_release/dh1/`. HOST-527 valida `PaletteFile` (big-endian, tamaños inválidos, reset y errores).
- Build release: `bash tools/build/build-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --release` -> `OK`; ejecución: `bash tools/run/run-demo.sh ... --config A500_release --wait-ms 1500` -> READY y `ok`.

## Motivo de las correcciones

- La primera versión reutilizaba los blobs de la 215, que son un patrón sintético de rayas diagonales; no era un tilemap legible. La 216 genera ahora su propio terreno coherente (hierba, camino, casa, lago con orilla, árboles, arbustos y flores).
- `StripComposer` (`engine/include/eng/field/strip_composer.hpp`) emitía un `DIWSTOP` fijo de 256 líneas sobre un anillo de 208; las filas inferiores leían fuera del anillo y mostraban basura. Se añadió `strip_diwstop_for_viewport()` y HOST-245 comprueba 208 (`0xfcc1`), 212 (`0x00c1`), 224 (`0x0cc1`) y 256 (`0x2cc1`), además de localizar el `MOVE DIWSTOP` emitido en la copperlist.

## Secuencia y visión (Ollama)

- Secuencia: `bash tools/run/run-demo.sh demos/techniques/amiga/playfield/216_file_tilemap_scroll --config A500_release --sequence-frames 8 --sequence-interval-ms 80 --screenshot out/tmp/216_file.png`; 8 frames en `out/run/216_file_tilemap_scroll/A500_release/sequence/`.
- Prompt canónico: `node tools/analyze/vision-final.mjs 216_file_tilemap_scroll out/run/216_file_tilemap_scroll/A500_release/sequence --demo-dir demos/techniques/amiga/playfield/216_file_tilemap_scroll --frames 5`; salida en `src/VISION.md` (modelo `qwen3-vl:8b-instruct-q8_0`).
- Pase C contra `src/INTENT.md`: `node tools/analyze/ollama-desc.mjs out/run/216_file_tilemap_scroll/A500_release/sequence 0,2,4,5,7 "<pregunta de elementos, continuidad y bordes>"`. Respuesta cruda: «Sí, todos los elementos esperados están presentes y son coherentes en la escena: hierba verde, camino de tierra horizontal, casa de dos alturas con tejado, ventana y puerta, lago azul con orilla clara a la izquierda, árboles, arbustos y flores. […] La casa se mueve hacia la izquierda […] El lago desaparece en la segunda imagen. […] No hay basura, ruido, bandas rotas, huecos ni pixeles extraños en los bordes ni en la imagen. La escena es coherente y los elementos están bien integrados visualmente.»

## Inspección visual directa

- PNG final `out/tmp/216_file.png` abierto y revisado: paisaje reconocible, sin franja corrupta en la fila inferior; el ancho útil de 320 px y las 208 líneas quedan dentro del marco. La captura y la secuencia muestran el desplazamiento horizontal del terreno sin cortes apreciables.

## Medidas

- `node tools/debug/measure-fps.mjs 216_file_tilemap_scroll A500_release --json` (config `A500_release`, ~20 s): **49,92 fps emulados / 49,88 fps host**, **142102 ciclos/frame**, **1,002 campos/frame**, cuantización 1 campo/frame, `detail=0x2160000`. La herramienta detecta ahora el fork `../WinUAE-DBG/bin` por defecto; antes usaba el WinUAE stock sin canal lateral y fallaba con `ECONNREFUSED`.
- `StripComposer` corrige el caso 208 de la 216; la 215 se reconstruyó con el mismo generador coherente y su propia validación (`215_asset_tilemap_scroll/VALIDATION.md`).
