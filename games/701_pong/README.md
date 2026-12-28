# 701 - PONG (segundo juego real D-only)

Juego 2D mínimo pero jugable escrito **solo** con `<eng/api/game_api.hpp>` y `eng::run_game(game, display)`: título, juego con palas/bola/IA, vidas y game over. Es el segundo consumidor D-only real del repositorio (además de `700_arkanoid`): no incluye cabeceras internas, no usa `INCBIN`, memoria ni registros.

```bash
bash ./tools/build/build-demo.sh games/701_pong --debug
bash ./tools/run/run-demo.sh games/701_pong --config A500_release
node tools/check/api-contract.mjs games/701_pong/src
```

## Controles

- **Pad 0 / teclado**: `Up`/`Down` o `key_held` mueven la pala derecha (también el ratón en `mouse.dy`).
- **Fuego / `Return` / cualquier pulsación**: inicia la partida desde el título y vuelve al título desde game over.
- **Escape**: sale ordenadamente con `app.request_stop()`.
- **IA**: la pala izquierda sigue la bola; el jugador tiene 3 vidas (pips naranjas arriba a la derecha).

## Implementación D

- `PlayScene` usa `eng::Collision::resolve` para muros y palas, `Screen::clear_box`/`fill_box` para objetos y pips, `Screen::text_words` para el HUD estático y `eng::Anim`/`Input`/escenas D.
- `TitleScene` y `OverScene` dibujan textos por palabras y esperan flanco o timeout; `Template` no interviene.
- Sin assets binarios: arte por rectángulos de paleta (fondo oscuro, palas cian/naranja, bola blanca).

## Evidencia

- Builds `A500_debug` y `A500_release` OK; `api-contract` limpio (solo `game_api.hpp`).
- Captura/serie en `out/tmp/701_pong_title.png`, `out/tmp/701_pong_play.png` y `out/run/701_pong/A500_release/sequence/`; `src/VISION.md` generado con Ollama (`qwen3-vl:8b-instruct-q8_0`).
- `vision-dynamics.json` declara seguimiento de bola y palas para `motion-audit`.
