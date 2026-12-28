# 000 - Plantilla de juego (Amiga, contrato D)

Juego 2D mínimo que usa **solo** `<eng/api/game_api.hpp>` y `eng::run_game(game, display)`: el juego describe *qué* quiere (dibujar, mover, animar) y el engine decide *cómo*. Es el segundo consumidor D-only del repositorio junto con `games/700_arkanoid`; no hay registros, `FramePlan`, `SceneResources`, `compose`, memoria ni copperlist en el código de juego.

```bash
bash ./tools/build/build-demo.sh games/000_template --debug
bash ./tools/run/run-demo.sh games/000_template --config A500_release
node tools/check/api-contract.mjs games/000_template/src
```

## El patrón

`main()` declara el `GameDisplay` (geometría, paleta e identidad) y llama `eng::run_game(game, display)`; `run_game` prepara memoria/display/audio y el bucle. El **juego** es el *composition root* de la lógica: empuja escenas (`push_scene`) cuyos `update`/`render` conducen el bucle (aquí, título → juego).

| Concepto | API D |
|---|---|
| Display (geometría/paleta/identidad) | `GameDisplay` + `eng::run_game` |
| Dibujo | `app.screen()`: `clear_box`, `fill_box`, `text_words`, `present` |
| Animación lógica | `eng::Anim` (`update`, `frame`) |
| Colisión | `eng::Collision` / `eng::Box` (`overlaps`, `resolve`) |
| Escenas / estados | `app.push_scene` / `set_scene` / `pop_scene` (`enter`/`exit`/`update`/`render`) |
| Entrada | `app.input()` (`pad0/pad1/mouse/keys`, flancos, `KeyRepeat`) |
| Guardado | `app.save()` (`eng::SaveStore`), `request_stop()` para salida ordenada |
| Audio | `app.play_music(nombre)` / `stop_music()`; `define_sfx` / `play_sfx` |

## Coste y límites

- La plantilla usa **dibujo por diferencias**: el fondo azul (índice 0) se limpia una sola vez y al moverse solo se borra la caja anterior (32×32) y se rellena la nueva. El HUD `TEMPLATE` se dibuja una vez con `text_words`.
- `fill_box` y `clear_box` son diferidos (se ejecutan en `present`); `text_words` es inmediato y se pinta un frame después de los rellenos iniciales para no ser borrado.
- Referencia de contrato: `docs/engine/architecture/GAME_API_V1_SPEC.md`; consumidor de referencia completo: `games/700_arkanoid`.
