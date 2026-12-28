# VALIDACIÓN - 701 Pong

Segundo juego real **D-only** (`#include <eng/api/game_api.hpp>` + `eng::run_game`), sin backend, memoria, Copper, Blitter ni `INCBIN` en la lógica. Ejercita `Screen::bitmap` con `source_y` (fondo estático + restauración de regiones), `Sprite`/`Anim`/`SpriteLayer`, `Projectiles`, `Collision::resolve`, `GameAssets`, `text_words` y `request_stop`.

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Builds | `bash tools/build/build-demo.sh games/701_pong --release` / `--debug` | OK; `.exe` release 280 496 B (< 550 000 B) |
| Contrato D | `node tools/check/api-contract.mjs` | OK (incluye `games/701_pong/src`; solo `game_api.hpp`) |
| Contrato v1.1 | `node tests/contract/api_v1/run.mjs` | 5 PASS; `projectiles.cpp` valida pool, step, release y rechazo al llenarse |
| FPS 20 s | `bash games/700_arkanoid/analyze-fps.sh games/701_pong A500_release --no-build --duration-ms 20000` | **PASS**: mediana 49,92 fps, **6/6** ventanas, dispersión 0,80, `stable=true` |
| Capturas | `out/tmp/701_pong_title.png`, `out/tmp/701_pong_play.png` | Título con fondo espacial + panel; juego con 3 pips, palas cian/naranja, bola animada, planeta/nebulosas/horizonte neón y FPS ≈ 49-50 |
| Visión local | `node tools/analyze/vision-final.mjs 701_pong out/run/701_pong/A500_release/seq_clean --demo-dir games/701_pong --frames 6` | `src/VISION.md` con `qwen3-vl:8b-instruct-q8_0`: pelota con contorno limpio, fondo intacto detrás de la pelota, sin artefactos |
| Dinámica | `node tools/analyze/motion-audit.mjs out/run/701_pong/A500_release/seq_clean --spec games/701_pong/vision-dynamics.json --out-dir out/run/701_pong/A500_release/seq_clean --ollama --require-vlm` | **PASS**: `changedPairs=5/5`, `ball travel=171.2px`, `paddle_left travel=59px`, `paddle_right travel=60px`, `vlm=OK` |

## Notas

- La secuencia raw se captura con `--sequence-frames 12` (monitor GDB) y se seleccionan los 6 frames limpios en `out/run/701_pong/A500_release/seq_clean` (sin frames parciales de captura); el estado de juego es auto-demo sin entrada.
- **Sin scroll/DPF de fondo**: la copia bitmap a pantalla completa por frame medía ~408k ciclos (17 fps) y las estrellas como objetos sueltos ~650k (11 fps); el diseño final es fondo estático con restauración de cajas pequeñas. El scroll de fondo real (DPF/fine scroll) queda pendiente en el host de escenario o una ruta de scroll D.
- Los disparos se validan en contrato (`projectiles.cpp`) y están activos con fuego/Return/clic; no se disparan en auto-demo para sostener 50 fps (un bolt añade 2 jobs de blit por frame activo).
- Sin verificar en este turno: partida humana completa con fuego mantenido a 50 fps (se midió el auto-demo sin bolts) y `analyze-size.sh --load-check`.
