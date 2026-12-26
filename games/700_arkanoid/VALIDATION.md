# VALIDACIÓN — 700 Arkanoid (R1)

Evidencia reproducible de R1 (vertical slice jugable; incluye ya 3 niveles y power-up). Fecha de las medidas: 2026-12-25. Configuración: `A500_release`, WinUAE-DBG, `WINUAE_GDB_PORT=2395`, `WINUAE_SIDE_CHANNEL_PORT=2455` (los scripts H2 respetan el entorno).

## Comandos y resultados

| Gate | Comando | Resultado |
|---|---|---|
| Build release A500 | `bash tools/build/build-demo.sh games/700_arkanoid --release` | OK (`700_arkanoid.A500_release.exe`, GCC 15.2.0; `main.cpp` a `-O2` y `assets.manifest.cpp` generado con `#pragma GCC optimize("no-tree-sra")` (DT-057); sin `build.args`; sin warnings; el prebuild regenera glifos/manifiesto) |
| Includes / contrato D | `node tools/check/api-contract.mjs` | OK: 1 fuente de juego (`src/main.cpp`), 2 manifiestos generados omitidos por política (DEC-007) |
| Contrato host | `node tests/contract/api_v1/run.mjs` | 4 PASS, 0 FAIL |
| fps 20 s | `bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build` | **PASS** mediana 49,92 fps; ventanas 6/6 >= 49; dispersión 0,31 (límite 4,99); `stable=true`; cuantización 1 campo; ventanas: 49,9/49,9/49,9/49,6/49,8/49,9/49,9/49,9 |
| fps 60 s (gate G1) | `bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build --duration-ms 60000` | **PASS** mediana 49,92 fps; ventanas 6/6 >= 49; dispersión 0,26 (límite 4,99); `stable=true`; ventanas: 49,9/49,9/49,8/49,9/50,0/49,8/50,0/49,9 |
| Secuencia + visión | `ENG_SETTLE_MS=12500 bash games/700_arkanoid/analyze-sequence.sh games/700_arkanoid --config A500_release --no-build --frames 6 --interval-ms 150` | PASS: 6 frames en juego activo (`out/run/700_arkanoid/A500_release/sequence`) + `src/VISION.md` (Ollama `qwen3-vl:8b-instruct-q8_0`, 5 frames); pelota con contorno limpio sin halo ni restos, score 000010→000020, paddle 32 px, HUD limpio |
| Tamaño + carga | `bash games/700_arkanoid/analyze-size.sh games/700_arkanoid A500_release --load-check` | **PASS**: `.exe` 344 696 B (62,7 % de 550 000; margen 205 304 B); carga A500 hasta READY = PASS |
| Manifiesto/assets | `node tools/check/asset-manifests.mjs` | OK: 4 manifiestos sincronizados |
| Checks estáticos | `encoding`, `md-wrap`, `links`, `doc-index`, `prior-art`, `raw-text-buffer`, `demo-raw-writes` | Ver sección «Checks» (todos verdes en los ficheros tocados; rojos preexistentes ajenos DT-054/055/056) |
| Host tests afectados | `bash tools/run-host-tests.sh tests/host/scene/354_scene_facade tests/host/ui/234_app_screen tests/host/contract/540_api_v1_contract_gates` | PASS (clear_box interleaved/FBO y contrato) |
| Consumidores | build `games/500_caverna` release A500 y `games/000_template` debug | Compilan/enlazan con los cambios de engine de R1 |

## Cómo se jugó / automatizó la partida de 60 s

La partida no requiere input externo: tras 300 frames (6 s) de título el juego pasa a `PlayScene`; a los 200 frames sin entrada del jugador se activa `auto_mode` (el paddle predice la caída de la bola y solo corrige mientras baja, con paso de 8 px; la bola se lanza cada 20 ticks). El modo demo se desactiva al primer input de ratón/pad. El ciclo completo título → juego (3 niveles, power-up, vidas, score) → game over → título cabe dentro de los 60 s de la medida.

## Notas de rendimiento (R1)

- Causa raíz de la mejora: `FramePlan::blit_job_within`/`commit_blit_job` optimizados, `clear_box` interleaved parcial en **un** blit (`height = h * planos`, `DMOD = row_bytes - words*2`), audio `MusicOnly` con `audio_config_for(MusicOnly)` (modo + máscaras válidas, sin mixer ni IRQ), y `App::play_sfx` con una sola búsqueda `bank().find_id`. Ver DT-058 y DEC-009.
- Repartos de carga inicial: `PlayScene` dibuja fondo → ladrillos 0..5 → ladrillos 5..10 + paddle + bola → HUD en 4 frames; `TitleScene`/`OverScene` reparten su fondo/textos en 4 frames para no superar el presupuesto de 50 Hz al entrar.
- `HostHud` (overlay de host) se pinta en el frame 60 y cada 128 frames (cadencia heredada de DT-052); `before_update` sondea pad/ratón/teclado.

## Limitaciones conocidas en R1 (no bloquean G1)

- **SFX sin sonido audible**: con `AudioMode::MusicOnly` el mixer SW no está arrancado; `define_sfx`/`play_sfx` funcionan en superficie y el banco tiene las 4 muestras, pero `play_sfx` devuelve -1. Los SFX sonarán al activar el perfil con mixer cuando sea sostenible a 50 Hz (H4/R2, DEC-009).
- **GCC 15.2.0 m68k `-O2` + `-ftree-sra`**: el registro del manifiesto generado se miscompilaba (la tabla perdía sprites); aislado a `-ftree-sra` en funciones inline de `eng/core/types/typed.hpp` y resuelto con `#pragma GCC optimize("no-tree-sra")` en la unidad de bootstrap generada (`assets.manifest.cpp`, `--boot-cpp`), sin bajar la demo a `-O1` ni `build.args` (DT-057).
- `src/main.cpp` mide 892 líneas (criterio de éxito final 300–500 líneas); la reducción queda para R2.
- Visión validada sobre la secuencia de juego activo; faltan secuencias de título, impacto/power-up, game over y transición de nivel (R2).
- Gates preexistentes rojos en HEAD, ajenos a R1: DT-054 (`casts`), DT-055 (`doc-coverage`), DT-056 (`215_scene_compose`, `391_sprite_scene`).
