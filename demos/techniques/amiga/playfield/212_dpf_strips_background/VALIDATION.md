# VALIDATION — Demo 212 (`dpf_strips_background`)

Informe de validación (F3/F4/F5 de `docs/guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md`). **Estado: VERIFICADA** en el alcance indicado abajo (ventana 320x212, framebuffer 320x427, DPF 3+3, scroll vertical, strips por línea).

## Medidas

| Medida | Comando | Resultado | Lectura |
|---|---|---|---|
| build | `build-demo.sh … --debug` | OK | sin warnings de la demo |
| fps debug | `node tools/debug/measure-fps.mjs 212_dpf_strips_background A500_debug --json` | **48,93 fps**, 1,022 campos/frame, 144.979 ciclos/frame, 8/8 ventanas estables | 50 fps; el PF1 guest añade ~2.900 ciclos/frame; sin él, 49,9 |
| ventana runtime | `bash tools/run-host-tests.sh tests/host/field/512_palette_strip_scroll` | OK: 2 y 3 sobre 4 líneas; 0 rechazado | la altura es `Config::window_height`, no un parámetro de plantilla |
| secuencia | `run-demo.sh … --settle-ms 1000 --sequence-frames 6 --sequence-interval-ms 800` | 6 frames, `Y` creciente y luego decreciente | scroll activo y determinista |
| visión | `vision-final.mjs 212_dpf_strips_background …/sequence --frames 5` | ser mecánico/cósmico, contornos limpios, sin artefactos | ver `src/VISION.md` (respuesta cruda) |
| sonda roja | build `DEMO_FLAGS=-DK212_PROBE_RED` | la ventana se vuelve roja | los MOVEs de tira llegan al área visible |
| sonda estática | build `DEMO_FLAGS=-DK212_FREEZE_SCROLL` | imagen coherente y nítida con `Y=173` | render, paleta y bitmap correctos sin scroll |

## Fallo encontrado y corrección (A/B)

**Síntoma**: con una sola copperlist parcheada en `render`, la imagen mostraba bandas de color incoherentes y solo la franja inferior coincidía con su línea. El usuario lo describió como «la única franja que se muestra bien es la inferior».

**Aislamiento**:

1. La sonda `K212_FREEZE_SCROLL` fijó `Y=173` y la imagen salió **correcta** (ser mecánico, cráneo, fuego y niebla, sin bandas erróneas): el render, la paleta y los punteros eran válidos; el fallo era del **parcheo dinámico**.
2. La sonda `K212_PROBE_RED` pintó todos los MOVEs de tira de rojo y la ventana se volvió roja: las tiras sí llegaban al área visible.
3. Una lectura por el canal lateral de la lista mostró `COP2LC` apuntando a la entrada 80 mientras el HUD decía `Y=54`; la lista se estaba parcheando mientras el Copper ejecutaba la ventana activa (carrera CPU/Copper). La paleta de una ventana y los punteros de otra se mezclaban.

**Corrección**: doble buffer de copperlist (`kLists=2`): cada frame se parchea la lista **inactiva** (WAIT de la ventana, `COP2LC` y 6 punteros) y se publica con `AmigaBackend::install_copper_list` en VBlank. El Copper ejecuta la lista activa; no hay carrera.

**A/B**: la captura con una lista muestra bandas incoherentes; la captura con doble buffer muestra la escena coherente (`out/run/212_dpf_strips_background/A500_debug/screenshot.png`).

**Coste**: el primer doble buffer bajó a 24,96 fps (2 campos/frame) porque el bucle de parcheo indexaba `m_words[index]` y las matrices 2D en cada iteración. Se izaron `words`, `wait1`, `wait2` y `scroll` fuera del bucle; la medida volvió a **49,92 fps** (1,002 campos/frame) sin PF1 guest. Con el PF1 guest: **48,93 fps** (1,022 campos/frame, 144.979 ciclos). El parcheo de la lista inactiva no añade coste relevante; el pico está en el arranque (construcción de las dos listas), no en el bucle.

## HUD

El overlay del host (`HostHud`) es síncrono y la escritura cruza a la UaeLib (`support/gcc8_c_support.c:231`). El coste **guest** de `tick` es ~10-15 ciclos por frame; `draw` hace `clear` + `text` (dos llamadas al host) y puede perder un VBlank: el coste de 2 campos no es CPU emulada, es latencia del host. `clear=false` no permite actualizar cada frame porque la capa de texto del host no tiene fondo (los glifos viejos quedan). Por eso `tick` corre cada frame y el overlay se pinta en el frame 50 (1 s, con la ventana de fps llena) y cada 250 frames (5 s). El **fps guest en PF1** usa `CanvasPlayfield` + `DiffText` y reconstruye el texto solo al cambiar la ventana de fps (1 s); cuesta ~2.900 ciclos/frame (48,93 fps). La secuencia muestra `F50 49.9FPS` en el host y `F190 47.9FPS` en PF1.
## Prompts de visión

Se usó el prompt canónico `tools/analyze/vision-prompt.txt` (idéntico para todas las demos) con 5 frames de la secuencia:

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

Respuesta cruda completa en [`src/VISION.md`](src/VISION.md). Resumen literal del modelo: «un ser mecánico o alienígena de gran tamaño […] múltiples extremidades, estructuras que parecen cables o tubos, y varios puntos de luz brillante de colores (naranja, azul, verde, púrpura) […] el contorno del objeto es limpio, sin halos ni artefactos visibles». El modelo interpreta el desplazamiento de la ventana como cambios de pose del ser; es una limitación esperada al juzgar un scroll vertical sobre una imagen estática, no un defecto de render.

## Alcance y límites

- **Cubierto**: ventana 320x212, framebuffer 320x427, DPF 3+3 con PF1 vacío, scroll vertical 0..215 a 1 línea/frame, strips por línea y doble buffer; la altura visible es runtime (`Config::window_height`); 171 verificada on-target; 256 rechazada en compilación (VSTART=0/WAIT en línea 0); fps, cadencia y visión en WinUAE `A500_debug`.
- **Sin verificar**: hardware real A500 (solo WinUAE con `cpu_cycle_exact`), ventana 256 (no soportada), scroll horizontal y PF1 con contenido de juego (el PF1 solo lleva el HUD de fps).
- **Fallback documentado**: la demo usa `run_frames_polling` + `takeover_system` por la familia 212/DT-011 (bajo SO vivo el camino de `Wait()` puede morir); ver `docs/debugging/investigaciones/212-vblank-irq-apagada-por-el-so.md`.

## Flicker y gates globales




- `flicker-baseline.json` declara `max_candidates: 0` y `max_blocks_low: 64`. La secuencia **step** (1 frame de juego entre capturas, `--sequence-step-frames 1`) permite a `temporal-detect.py` compensar el desplazamiento vertical por correlación de fase; el detector no encuentra candidatos (`0`) y los bloques bajos quedan por debajo del umbral.
- `tools/test-regression.sh --flicker --require-flicker-ok --demo demos/techniques/amiga/playfield/212_dpf_strips_background` pasa. Los gates individuales (`demo-docs`, `magic-fail`, `encoding`, `links`, `demo-numbering`, `md-wrap`, `generic-headers`, `demo-ergonomics`) pasan. DT-047 y DT-048 están resueltas en `ROADMAP_DEUDA_TECNICA.md`.

## Deuda abierta

Ninguna propia. El asset depende de `png2amiga` y del viewer `assets/amiga/fromthe/fromthe.cpp`; el tool valida el formato y falla si cambia.
