# VALIDACIÓN - 703 CAVERNA STAGE

Corte D-only de la capa de mundo de `500_caverna` por la ruta de escenario/DPF (`eng::run_stage_game` + `eng::StageTilemap` + `TilemapWorld` interno del host). Sin actores/HUD/audio todavía (ver `README.md`).

## Presupuesto por frame (A500/OCS)

Presupuesto PAL: **~142.102 ciclos/frame** a 50 Hz; display DPF 3+3 (320×208 visibles, 6 planos HW) ≈ **15.360 palabras/campo** de DMA de bitplanes (2 campos de 3 planos × 5.120 palabras).

- **Chip**: activos del manifiesto = `cave_bank` 12.288 B + `cave_tiles` 16.384 B + `terrain_bank` 12.288 B + `terrain_tiles` local 16.384 B + paleta 64 B = **57.408 B**; bloques interleaved prebuilt por el host = 2 × 12.288 B = **24.576 B**; a eso se suma el bitmap/anillo y copperlists de `TilemapWorld`/`Xlimited` propiedad del `App` (mismo perfil que 500; release `.exe` 431.848 B < 550.000 B, el resto de almacenamiento de mundo va en `.data` del `App`).
- **Jobs de Blitter por frame**: **0 del juego**. El scroll es hardware: `TilemapWorld`/`XlimitedScene` mantiene el anillo X/Y de 240 px, mueve la cámara con `set_camera` y compone/parchea la copperlist; el coste de scroll/anillo lo absorbe el plan del motor (no hay copias de pantalla completa ni `fill_box` por tile en el bucle).
- **DMA/CPU**: display DPF 3+3 (~15.360 palabras/campo) + Copper; la CPU del juego solo actualiza `scroll_x` (2/4 px por frame, ping-pong) y llama a `request_stop` si procede; no recorre celdas ni pinta píxeles en runtime.
- **Medido**: gate `tools/check/game-quality-gate.sh games/703_caverna_stage` **PASS** (60 s, 49,92 fps, 6/6 ventanas, dispersi?n 0,26, captura live, `motion-audit` scroll horizontal y VLM local).

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Build | `bash tools/build/build-demo.sh games/703_caverna_stage --release` | OK; `.exe` 431.848 B (< 550.000 B) |
| Contrato D | `node tools/check/api-contract.mjs games/703_caverna_stage/src` | OK (solo `game_api.hpp`, sin `TilemapWorld`/`Xlimited`/Copper en el juego) |
| FPS 60 s | `bash tools/check/game-quality-gate.sh games/703_caverna_stage` | **PASS**: mediana 49,92 fps, **6/6** ventanas, dispersi?n 0,26, `stable=true` (142.102 ciclos/frame) |
| Secuencia live + dinámica | `motion-audit --ollama --require-vlm` sobre `out/run/703_caverna_stage/A500_release/live_sequence` | PASS + `VISION.md` (cueva/terreno desplazándose sin bloque suelto ni artefactos) |
| Captura | `out/tmp/703_caverna_play.png` | Cueva + terreno DPF sin el bloque de staging en la parte alta |

## Notas de migración

- `StageTilemap` es la nueva pieza D v1.2: dos `Tilemap` (fondo/terreno), `Palette`, geometría 320×208, 16×16, 3 planos, anillo 240 y cámara. El host `ScrollStageHost::materialize_tilemap` construye el `TilemapWorld` DPF y convierte los bancos D a bloques interleaved; no requiere que el juego nombre tipos internos.
- **Staging**: `terrain_tiles.dat` de 500 ten?a terreno en las filas 14..19 y con el anillo de 240 px aparec?a un bloque arriba a la derecha; corregido en `games/500_caverna/src/caverna_art.cpp` (`build_map` deja vac?as esas filas) y asset regenerado. 703 apunta ya al asset de 500; captura de control de 500 (`out/tmp/500_caverna_fixed.png`) sin bloque.
- **Pendiente para migrar 500 entero**: actores D de escenario (sprites HW/BOB) + física/colisiones (Kinematic/Collision), HUD de juego, audio por nombre y gates de 500; `main.cpp` de 500 sigue sobre `DpfWorld` interno hasta cerrar esa API.
