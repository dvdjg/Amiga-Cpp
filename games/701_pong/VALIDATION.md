# VALIDACIÓN - 701 Pong

Segundo juego real **D-only** (`#include <eng/api/game_api.hpp>` + `eng::run_game`), sin backend, memoria, Copper, Blitter ni `INCBIN` en la lógica. Ejercita `Screen::bitmap` con `source_y` (fondo estático + restauración de regiones), `Sprite`/`Anim`/`SpriteLayer`, `Projectiles`, `Collision::resolve`, `GameAssets`, `text_words` y `request_stop`.

## Presupuesto por frame (A500/OCS)

Presupuesto PAL: **~142.102 ciclos/frame** a 50 Hz; display 320×256×4 = **20.480 palabras/campo** de DMA de bitplanes. El juego **no** copia ni limpia pantalla completa en el bucle.

- **Chip propio del juego**: activos procedurales = `bg` 40.960 B (320×256×4) + `ball` 1.024 B + `paddle_cyan` 1.536 B + `paddle_orange` 1.536 B + `lives` 3.072 B + `bolt` 256 B = **48.384 B**; el resto de buffers/copperlists los gestiona el engine (release `.exe`: 280.496 B, cabe en el perfil de juego).
- **Primer frame de cada escena**: 1 `CopyRect` de fondo (4 planos, una vez) + sprites/pips de arranque; `text_words` una vez en el segundo frame. No se repite.
- **Frame estable sin disparos**: restauración de bola = 1 `CopyRect` plano (16×8, 16 palabras) + `sprite` bola = 1 job; palas = solo cuando se mueven por la zona muerta: 1 `CopyRect` de franja vaciada (16×≤4) + 1 `sprite` cada una; pips = 0 jobs salvo cambio de vida (restauración 64×8 + `sprite lives` = 2 jobs). Total típico **2–6 jobs de Blitter/frame**; sin `fill_box` por partícula/estrella y sin copias de pantalla completa.
- **Disparos**: `eng::Projectiles` (pool 32). Bolt activo = 2 jobs/frame (1 restauración `CopyRect` 16×4 + 1 `sprite`); velocidad 8 px/frame, vida 42 frames, `has_shot` limita a **1 bolt por bando**, fuego por flanco (edge-trigger) y cooldown 24 frames; la IA dispara como máximo cada 900 frames en auto-demo o cada 300 con control humano. Peor caso 2 bolts activos = **+4 jobs** y nunca de forma continua en el auto-demo.
- **DMA/CPU**: los blits son de 1–2 palabras × pocas filas (decenas de palabras/frame), muy lejos de las 20.480 palabras/campo de bitplanes; la lógica (`Projectiles::step`, 32 slots, rebotes Q8, `Collision::resolve`) no reserva memoria ni usa división en el camino caliente.
- **Medido (release, 20/60 s)**: `analyze-fps` **PASS**, mediana **49,92 fps**, **6/6** ventanas, dispersión **0,45**, `stable=true` en 60 s; con fuego mantenido por joystick (`--joy 1:fire`, 15 s) **PASS 49,51 fps, 4/6 ventanas** (el flanco hace que no haya tormenta de bolts). `analyze-fps` 20 s: 49,92 fps, 6/6, dispersión 0,80.

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Builds | `bash tools/build/build-demo.sh games/701_pong --release` / `--debug` | OK; release 280.496 B (< 550.000 B) |
| Contrato D | `node tools/check/api-contract.mjs games/701_pong/src` | OK (solo `game_api.hpp`) |
| Contrato v1.1 | `node tests/contract/api_v1/run.mjs` | 5 PASS; `projectiles.cpp` valida pool, step, release y rechazo al llenarse |
| FPS 60 s | `bash games/700_arkanoid/analyze-fps.sh games/701_pong A500_release --no-build --duration-ms 60000` | **PASS**: mediana 49,92 fps, **6/6** ventanas, dispersión 0,45, `stable=true` |
| FPS con fuego | `... --duration-ms 15000 --joy 1:fire` | **PASS**: mediana 49,51 fps, 4/6 ventanas (edge-trigger, sin fuego continuo) |
| Disparos/colisiones | `bash games/701_pong/analyze-shots.sh` | **PASS**: captura live 16 frames; `playerTravel=224px`, `aiTravel=224px`, `playerImpact=true`, `aiBolt=true`, `aiImpact=true`; VLM propio en `out/tmp/vision701_shots/src/VISION.md` |
| Captura live + dinámica | `tools/check/game-quality-gate.sh games/701_pong` | Captura live `out/run/701_pong/A500_release/live_sequence`, `motion-audit --ollama --require-vlm` PASS, `VISION.md` regenerado |
| Capturas | `out/tmp/701_pong_title.png`, `out/tmp/701_pong_play.png` | Título con fondo espacial; juego con pips, palas, bola y fondo intacto |

## Notas

- La secuencia normal se captura por **canal lateral live** (`tools/run/live-capture.mjs`) para no depender del fallback de monitor GDB, que devuelve frames parciales; las capturas de disparos usan `directed_shots.mjs` por la misma vía.
- **No incluye scroll/DPF de fondo en el sustrato planar**: el fondo es estático con restauración de cajas pequeñas; el scroll hardware está en `games/702_scroll_stage` (ruta `run_stage_game`/`BackgroundLayer`). Copiar el bitmap completo por frame medía ~408k ciclos (17 fps) y las estrellas con `fill_box` ~650k (11 fps): descartado por presupuesto (§0.1 de AGENTS).
- Los disparos se validan además en contrato (`projectiles.cpp`); en auto-demo sin fuego no se disparan para sostener 50 fps.
