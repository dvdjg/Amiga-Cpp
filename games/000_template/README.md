# 000 — Plantilla de juego (Amiga)

Juego 2D mínimo que usa **solo la fachada** (`eng/api/api.hpp`): el juego describe *qué* quiere
(dibujar, mover, animar) y el engine decide *cómo*. No hay registros, `FramePlan`, `SceneResources`,
`compose`, memoria ni copperlist en el código de juego.

```bash
bash ./tools/build/build-demo.sh games/000_template --debug
bash ./tools/run/run-demo.sh games/000_template
```

## El patrón

`main()` es el **composition root** (una vez): elige el perfil de memoria (`configure_game_memory`),
declara el `GameDisplay` (geometría + paleta + efectos) y arranca (`set_display` + `start`). El
**juego** es el *composition root* de la lógica: empuja escenas (`push_scene`) cuyos
`update`/`render` conducen el bucle (aquí, título → juego).

| Concepto | API |
|---|---|
| Memoria (pool, tamaños) | `backend.configure_game_memory()` — automático por hardware |
| Display (planos, paleta, gradiente) | `GameDisplay` + `app.start()` |
| Dibujo | `app.screen()`: `clear_box`, `fill_box`, `fill`, `frame`, `line`, `sprite`, `bitmap`, `c2p` |
| Objetos / animación | `eng::graphics::Sprite`, `eng::graphics::Anim` |
| Colisión | `eng::Box::overlaps` / `intersection` |
| Escenas / estados | `app.push_scene` / `set_scene` / `pop_scene` (`enter`/`exit`/`update`/`render`) |
| Entrada | `app.input()` (`pad0/pad1/mouse/keys`) |
| Audio | `app.play_music(name)` / `stop_music()`; `app.audio().play_sfx(name)` |
| Mensajes (mini-SO) | `app.port()` |

## Coste y límites

- **Medida release (2026-12-23)**: `bash tools/run/run-demo.sh games/000_template --config A500_release ...` + `node tools/debug/measure-fps.mjs 000_template A500_release` dan **49,77 fps PASS** (142 676 ciclos/frame, 1,006 campos/frame, ventanas 49,5–50,1). El bucle usa **dibujo por diferencias**: el fondo azul (color 0) se limpia una sola vez al entrar en la escena y en cada movimiento solo se borra el cuadrado anterior (32×32) y se rellena el nuevo; el texto del HUD por CPU (~24 k ciclos/glifo) se refresca cada 256 frames. Un `clear_box`/`fill_box` a pantalla completa por frame costaba 24,7 fps (2 campos/frame); el HUD cada segundo dejaba 48,9 fps.
- **Nota de CLI**: `run-demo` no tiene `--release`; usar `--config A500_release` para validar esa build (sin la opción, el runner elige la build de mayor prioridad disponible).
- `fill_box` hace cookie-cut (`D = (A & B) | (~A & C)`, `$CA`): la máscara de borde va por A
  (`AFWM`/`ALWM`), el color por B y el destino se realimenta por C, así que en un rect **no
  alineado a 16 px** los píxeles fuera del rect se **preservan**. Alinear `b.x`/`b.w` sigue siendo
  lo más barato (un solo blit por palabra completa).
- **No mezclar inmediato con diferido**: `fill`/`clear` usan el rasterizador (CPU o Blitter
  inmediato) y se vuelcan **ya**, mientras `clear_box`/`fill_box`/`sprite`/`text`/`frame` se
  **encolan** y se ejecutan en `present`. Dibujar un `fill` antes de un `clear_box` diferido hace
  que el `clear` lo borre.
- **Gaps de la fachada** (roadmap §4–§9):
  - **`screen().text`** usa el rasterizador de fuente por **CPU** (~24 k ciclos/glifo → ~2 campos
    por línea); la ruta por Blitter existe (`draw_text_blit`) pero no está cableada a la fachada.
  - La geometría de assets (el `desc` del `Sprite`) sigue siendo dato del juego; la 213 ya saca los
    blobs a un manifiesto (`assets.manifest.hpp`), pero falta el **generador** que emita el header
    desde un manifiesto de datos (§4).
  - Cámara/tilemap de juego (§7) y unificación de vocabulario (§8) pendientes.

