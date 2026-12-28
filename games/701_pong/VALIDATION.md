# VALIDACIÓN - 701 Pong

Segundo juego real **D-only** (`#include <eng/api/game_api.hpp>` + `eng::run_game`), sin backend, memoria, Copper, Blitter ni `INCBIN` en la lógica.

## Evidencia

| Gate | Comando | Resultado |
|---|---|---|
| Builds | `bash tools/build/build-demo.sh games/701_pong --release` / `--debug` | OK (`701_pong.A500_release.exe`, `701_pong.A500_debug.exe`) |
| Contrato D | `node tools/check/api-contract.mjs` | OK (incluye `701_pong/src`, solo `game_api.hpp`) |
| Captura título/juego | `run-demo.sh games/701_pong --config A500_release --screenshot out/tmp/701_pong_title.png` y `...701_pong_play.png` | Título `PONG 701` + `PRESS FIRE`; juego con palas cian/naranja, bola blanca, `PONG` y pips naranjas de vidas |
| Visión local | `node tools/analyze/vision-final.mjs 701_pong out/run/701_pong/A500_release/sequence --demo-dir games/701_pong --frames 6` | `src/VISION.md` generado con `qwen3-vl:8b-instruct-q8_0`: fondo azul, texto PONG, pips, palas y pelota en movimiento sin artefactos |
| Dinámica | `node tools/analyze/motion-audit.mjs out/run/701_pong/A500_release/sequence --spec games/701_pong/vision-dynamics.json --ollama --require-vlm` | **PASS**: `changedPairs=5/5`, `ball travel=20.1px`, `paddle_left travel=98px`, `vlm=OK` |

## Notas

- La pala derecha no se mueve en la captura automática (requiere input del jugador); la IA mueve la izquierda y la bola. El cursor del host aparece en la esquina inferior derecha en las capturas del monitor; el spec de dinámica restringe el ROI de la bola para no confundirlo con el cursor.
- El juego no usa assets binarios; el arte es de rectángulos de paleta y texto `text_words`. `Escape` llama `app.request_stop()`.
- SIN VERIFICAR: partida humana completa a 50 fps con input real y medición `analyze-fps`/`analyze-size` (no se ejecutaron en este turno).
