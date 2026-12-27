# VALIDACIÓN — 228 parallax DPF 3+3 (`run_stage_game`)

Configuración: `A500_release`, WinUAE-DBG (fork con registros custom vivos), `WINUAE_GDB_PORT=2395`, `WINUAE_SIDE_CHANNEL_PORT=2455`, build `-O2` con arte generado en `src/prebuild.sh`.

## Render y movimiento

- **Secuencia + VLM**: `bash games/700_arkanoid/analyze-sequence.sh demos/techniques/amiga/playfield/228_parallax_stage --config A500_release --no-build --frames 6 --interval-ms 300 --wait-ms 1500 --demo-dir demos/techniques/amiga/playfield/228_parallax_stage` → 6 frames en `out/run/228_parallax_stage/A500_release/sequence` y `src/VISION.md` (modelo `qwen3-vl:8b-instruct-q8_0`, prompt canónico, 5 frames). El VLM describe cielo con estrellas y nubes, cordillera púrpura, franja verde y mar azul, islas/cristales/aves/columnas/postes en primer plano, sin artefactos ni restos; en la secuencia los objetos de primer plano salen por el borde izquierdo limpiamente. Revisión de píxeles: 0 píxeles negros en las 256 líneas (sin bandas negras ni huecos).
- **Registros/CRC con `hw-trace`**: `node tools/debug/hw-trace.mjs 228_parallax_stage A500_release --frames 4 --delay-ms 1000 --out out/tmp/hw-trace/228-trace.ndjson --json` → `BPLCON0=0x6600` (6 planos + DPF), `BPLCON2=0x0`, `BPLCON3=0xc00`, `BPL1MOD=BPL2MOD=90`, `DMACON=0x23c0`, `BPLCON1` cambia cada muestra (`108, 18, 182, 108`), `BPL1..6PT` alternan/avanzan entre buffers (`BPL1PTL 47400→47404`, `BPL2PTL 57716→57718`, ...) y `fbCrc` por frame (`0x89c205f5`, `0x741ecfbd`, `0xa83b4bc0`, `0x357474cf`).

## Rendimiento

- `node tools/debug/measure-fps.mjs 228_parallax_stage A500_release --json --duration-ms 20000` → emulado **49,93 fps**, host 49,87 fps, **142 075 ciclos/frame**, 1,001 campos/frame, **mediana 49,92 fps (PASS)**, `stable=true`, `quantizedFields=1`, ventanas 49,77–50,27.
- `README.md` de la demo y `src/INTENT.md` describen las dos capas, el arte propio y la evolución temporal.

## Límites

- El `ScrollStageHost` conduce el motor DPF a través del hook `stage_begin_dpf` que aporta el juego (`TilemapWorld`); generalizar la configuración DPF dentro del host (sin que el juego nombre el motor de tiles) queda pendiente.
- La validación VLM es complementaria: no sustituye la revisión de `src/VISION.md` ni las medidas de fps/registros.
- **Validación dinámica (2026-12-27):** `vision-dynamics.json` declara `scroll` horizontal con desplazamiento mínimo y dirección `left`, además de diff global y VLM local (`expect`: dos capas de parallax continuas). `motion-audit.mjs --ollama --require-vlm` sobre la secuencia de 6 frames: **PASS** (`changedPairs=5/5`, `maxChange=26,40 %`, `scrollx=[-22,-22,-22,-12,-22]`, VLM local `OK`: «desplazamiento horizontal continuo sin artefactos»). El spec queda incluido en `tools/check/demo-dynamics.mjs` (fuera del baseline histórico) y `tools/test-regression.sh --demo` lo ejecuta en cada regresión.
