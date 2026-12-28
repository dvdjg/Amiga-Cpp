# VALIDACIÓN - 703 CAVERNA STAGE

Corte D-only de `500_caverna`: mundo DPF 3+3 (`StageTilemap`) + jugador con salto/gravedad/colisión de tiles + 8 enemigos como sprites HW (`StageApp::add_sprite/move_sprite`), cámara con scroll hardware. Sin IA de enemigos, proyectiles, HUD de juego ni audio todavía (ver `README.md`).

## Presupuesto por frame (A500/OCS)

Presupuesto PAL: **~142.102 ciclos/frame** a 50 Hz; display DPF 3+3 (320×208, 6 planos HW) ≈ **15.360 palabras/campo** de DMA de bitplanes.

- **Chip**: tilemaps/paleta de 500 = 12.288 + 16.384 + 12.288 + 16.384 + 64 = **57.408 B**; 5 bitmaps de actores (16×16×2) = **320 B**; bloques interleaved prebuilt PF1/PF2 = 2 × 12.288 = **24.576 B**; bitmap/anillo y copperlists de `TilemapWorld`/`Xlimited` propiedad del `App`. Release `.exe`: **461.768 B** (< 550.000 B).
- **Jobs de Blitter del juego por frame**: **0**. El scroll/DPF y los 9 sprites HW (jugador + 8 enemigos) los conduce `TilemapWorld`/`SpriteDirectorPass` por Copper/placements; el juego solo actualiza posiciones de pantalla (`move_sprite`) y la cámara; sin copias de pantalla ni fills por tile.
- **DMA/CPU**: display DPF 3+3 (~15.360 palabras/campo) + Copper; la CPU del juego actualiza posición/colisión del jugador contra celdas de `Tilemap` (unos pocos `tile_at` por frame) y 9 posiciones de sprites; sin bucles por píxel.
- **Medido (60 s, gate)**: `analyze-fps` **PASS**: mediana **49,92 fps**, **6/6** ventanas, dispersión **0,66**, `stable=true` (142.102 ciclos/frame, 1,002 campos/frame).

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Build | `bash tools/build/build-demo.sh games/703_caverna_stage --release` | OK; `.exe` 461.768 B |
| Contrato D | `node tools/check/api-contract.mjs games/703_caverna_stage/src` | OK (solo `game_api.hpp`) |
| Gate de calidad | `bash tools/check/game-quality-gate.sh games/703_caverna_stage` | **PASS**: FPS 60 s 49,92 / 6/6 / 0,66; captura live; `motion-audit` scroll+VLM OK; `VISION.md` |
| Captura live | `out/run/703_caverna_stage/A500_release/live_sequence/frame_000.png` | Cueva+terreno DPF, jugador naranja y 8 enemigos visibles; sin bloque de staging |
| 500 staging | `caverna_art::build_map` + `assets/terrain_tiles.dat` | Filas 14..19 vacías; captura `out/tmp/500_caverna_fixed.png` sin bloque; 703 reutiliza el asset de 500 |

## Notas de migración

- `StageTilemap` (v1.2) + `StageApp::set_tilemap` materializa `TilemapWorld` DPF 3+3 desde dos `Tilemap`/`Palette` D; `add_sprite`/`move_sprite`/`remove_sprite` añaden actores HW (hoja `Bitmap` 16×16×2 interleaved; hasta 16 slots, 24 actores/20 visuales en el mundo).
- `terrain_tiles.dat` de 500 se corrigió en origen (`build_map` deja vacías las filas 14..19 de staging) y se regeneró; el bloque de terreno arriba a la derecha que aparecía con el anillo de 240 px ya no existe.
- **Pendiente para migrar 500 entero**: IA/patrulla y animación de enemigos (2 frames), colisión jugador-enemigo, proyectiles/chispas (más alta/baja de actores y reutilización de visuales), HUD de juego, audio por nombre y gates de 500; `500_caverna/src/main.cpp` sigue sobre `DpfWorld` interno.
