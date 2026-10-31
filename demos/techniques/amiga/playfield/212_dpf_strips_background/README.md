# 212 — fondo DPF de tiras desde un único framebuffer (320x427)

Tutorial de **fondo de dual playfield** con una imagen precocinada por `png2amiga` (`--mode lores --dpf --strips`). La imagen completa vive en **un solo framebuffer** de 320x427 (102.480 B, 6 planos interleaved); una ventana de 320x212 se desliza en vertical sobre ella y las **tiras de paleta por línea** del Copper siguen a la imagen. No hay tiles, ni streaming, ni repintado: el coste por frame es parchear la copperlist inactiva y publicarla en VBlank.

```bash
bash ./tools/build/build-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --debug
bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background
```

## Qué muestra

- **DPF 3+3** (`BPLCON0` con `DBLPF`, 6 planos): PF1 (planos 1,3,5) queda vacío en el asset y se usa para el **HUD de fps guest**; PF2 (planos 2,4,6) es la imagen de 8 colores por línea. El bitmap es interleaved (240 B por fila de 6 planos) y `BPL1MOD`/`BPL2MOD` dejan que Agnus salte a la fila siguiente (PF1: 80; PF2: 200).
- **Un framebuffer, no tiles**: los 320x427 están contiguos en Chip y la ventana visible de 212 líneas se desplaza cambiando los 6 punteros `BPLxPT` (240 B por línea). No hay anillo, atlas ni celdas.
- **Strips por línea**: por cada línea de imagen el asset guarda 9 MOVEs de paleta base y 20 MOVEs de tira. La lista completa (427 entradas, 62 palabras por entrada) se emite una vez con `eng::copper::SchedulerT`; cada frame se parchean solo las WAIT de la ventana visible y los punteros.
- **Scroll vertical ping-pong**: 1 línea por frame entre `0` y `215`; la imagen completa se revela en la subida (~4,3 s) y el ciclo completo (subida y bajada) dura ~8,6 s. El HUD del host muestra `Y=<línea> up/down`, frames y fps.
- **Doble buffer de copperlist**: se parchea la lista **inactiva** y se publica con `AmigaBackend::install_copper_list` en VBlank. Con una sola lista, el parcheo competía con el Copper que ya estaba ejecutando la ventana y las tiras se aplicaban a la línea equivocada (síntoma: solo la franja inferior se veía bien). Ver `VALIDATION.md`.
- **Ventana configurable**: el alto visible es `Config::window_height` (runtime), no un parámetro de plantilla; el test HOST-512 cubre dos alturas (2 y 3 sobre 4 líneas). On-target están verificadas 171 y 212; 256 se rechaza en compilación (`VSTART=0`/WAIT en la línea 0: ruido horizontal).

## Asset

El fuente es el viewer de `png2amiga` `assets/amiga/fromthe/fromthe.cpp` (imagen de 320x427, lores 6bpl + DPF + Strips, paleta OCS de 12 bits). El prebuild lo convierte con:

```bash
node tools/assets/png2amiga-viewer-to-asset.mjs \
  --input assets/amiga/fromthe/fromthe.cpp --name fromthe --out out/assets/fromthe
```

Salidas (ignoradas por git, en `out/assets/fromthe/`):

| Fichero | Contenido |
|---|---|
| `fromthe_planes.bin` | 102.480 B: 6 planos interleaved, 40 B por plano y fila, big-endian u16 |
| `fromthe_strips.bin` | 49.532 B: 427 líneas × 29 MOVEs (9 base + 20 de tira), pares (índice COLOR, valor RGB444) |
| `fromthe_asset.h` | constantes, paleta base y `extern` de los dos binarios |

El tool valida la forma regular del viewer (62 palabras por línea, WAIT en vp=44+y y hpos 0x38/0xE0) y falla si `png2amiga` cambia el formato. Los binarios se incrustan en `.MEMF_CHIP`/`.rodata` con `.incbin`; los planos los lee el DMA y las tiras la CPU en `init`.

## Búsqueda previa

Antes de escribir la demo se revisaron las abstracciones existentes: `eng::copper::SchedulerT`/`ListBuilder` (emisión de MOVE/WAIT y slots tipados), `eng::playfield::emit_field_display_header` (cabecera canónica DMACON/BPLCONx/DIW/DDF/paleta), `eng::copper::patch_data`/`patch_wait` (parcheo por frame), `eng::debug::HostHud` (HUD del host) y `eng::scene::RasterLayout` (bandas con paleta, limitada a 8 tramos). También se evaluaron `eng::playfield::XlimitedDisplayComposer` (un `ColorZone` por línea, pero sin 427 entradas ni scroll Y por punteros) y `eng::playfield::FlatScrollPlayfield` (bitmap continuo, pero single-playfield y sin strips). La combinación elegida reutiliza el scheduler y la cabecera del engine y añade solo la tabla de tiras y el doble buffer en la demo.

## Verificación

- **48,93 fps** en `A500_debug` (`measure-fps` con el fps guest PF1), 1,022 campos/frame, 144.979 ciclos/frame, 8/8 ventanas estables; sin el PF1 guest el HUD del host a 5 s daba 49,9 fps. El PF1 guest añade ~2.900 ciclos/frame.
- **HUD vivo**: `HostHud::tick` calcula la ventana de fps cada frame (~10-15 ciclos guest) y el overlay se redibuja a 1 s (primer texto) y cada 5 s; la secuencia muestra `F50 49.9FPS` y `F300 49.9FPS`. `draw` cruza a la UaeLib del host (`clear` + `text`) y puede perder un VBlank; no es coste de CPU emulada. El `clear` es obligatorio: la capa de texto del host no tiene fondo.
- **Fps guest en PF1**: un `CanvasPlayfield` de 3 planos fijo (BPL1/3/5) recibe `DiffText` con `F<frame> <fps>FPS`; el texto se reconstruye solo cuando cambia la ventana de fps (1 s) para no repintar una celda cada frame. PF2 sigue scrolleando; PF1 no. `K212_NO_PF1_TEXT` lo desactiva para A/B.
- Secuencia de 6 frames a 800 ms: la ventana recorre la imagen y el modelo de visión local describe el ser mecánico/cósmico sin artefactos; ver `src/VISION.md`.
- Sondas de diagnóstico (compilación, sin coste en la build normal): `-DK212_PROBE_RED` pinta de rojo todos los MOVEs de tira (comprueba que llegan al área visible); `-DK212_FREEZE_SCROLL` fija `Y=173` para separar el render estático de la carrera del scroll dinámico.

## Límites

- La ventana visible por defecto es 320x212 (VSTART=44, VSTOP=256) para no cruzar la línea 255 y evitar el par de overflow del Copper. El resto de la pantalla queda en borde negro; el framebuffer sí contiene las 427 líneas. La altura visible es **runtime** (`Config::window_height`): 171 verificada; 256 no está soportada (VSTART=0/WAIT en línea 0).
- PF1 está vacío en el asset; la demo lo usa para el HUD de fps guest, no para una capa de juego.
- El ancho es 320 px exactos: no hay scroll horizontal ni margen lateral.
- La paleta por línea usa la rejilla de 16 px de `png2amiga` para 6 planos; los MOVEs de tira se emiten seguidos y el DMA de 6 planos marca su cadencia.
