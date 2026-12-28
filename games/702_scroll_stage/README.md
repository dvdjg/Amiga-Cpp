# 702 - SCROLL STAGE (scroll hardware D de escenario)

Escena D de escenario para A500/OCS escrita solo con `<eng/api/game_api.hpp>` y `eng::run_stage_game(game, display)`. Declara una `eng::BackgroundLayer` sobre un bitmap procedural de 640×256×3 (cristales, paisaje synthwave, planeta, sol rayado, mar); el host de escenario monta `BitmapStage`/`FlatScrollLayer` y mueve la cámara con scroll por hardware, **sin copias de pantalla completa por frame**.

Es el consumidor D-only de la ruta de escenario F1/F3 (`StageSurface` + `BackgroundLayer`) y la alternativa a la copia CPU de fondos en juegos planares: sirve para fondos con scroll horizontal continuo a 50 fps.

```bash
bash ./tools/build/build-demo.sh games/702_scroll_stage --release
bash ./tools/run/run-demo.sh games/702_scroll_stage --config A500_release --wait-ms 1500 --settle-ms 800 --screenshot out/tmp/702_scroll_play.png
node tools/check/api-contract.mjs games/702_scroll_stage/src
```

## Controles

- **Flechas derecha/izquierda** o pads: fijan la dirección del scroll (por defecto avanza hasta 320 px y vuelve en ping-pong automático).
- **Arriba / abajo**: velocidad 2 o 1 px/frame.
- **Escape**: `app.request_stop()` y salida ordenada.

## Implementación D

- `BackgroundLayer` con `bitmap = app.assets().bitmap("bg")`, `view_w=320`, `view_h=256`, `y=0`, `depth=0`, `parallax_shift=0`; el juego solo avanza `bg.scroll_x` y consulta `app.surface()`.
- El fondo (640×256×3, interleaved) y su manifiesto se generan en `assets/gen-assets.mjs` + `src/prebuild.sh`; el bootstrap generado registra el bitmap en el backend (`eng_game_register_assets`).
- Sin `Screen`, sin `stage_begin_dpf` y sin cabeceras internas: el host materializa la capa principal en `BitmapStage`/`FlatScrollLayer` y compone/instala la copperlist por frame.

## Evidencia

- Builds debug/release OK; `api-contract` limpio (solo `game_api.hpp`).
- `analyze-fps` 20 s: PASS con mediana ≈50 fps, 6/6 ventanas y `stable=true` (ver `VALIDATION.md`).
- Secuencia + `VISION.md` + `motion-audit` (scroll horizontal en `vision-dynamics.json`) PASS; captura `out/tmp/702_scroll_play.png`.
