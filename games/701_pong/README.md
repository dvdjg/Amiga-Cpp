# 701 - PONG (segundo juego real D-only)

Juego 2D jugable escrito **solo** con `<eng/api/game_api.hpp>` y `eng::run_game(game, display)`: título, juego con palas/bola/IA, vidas y game over. Es el segundo consumidor D-only real del repositorio (además de `700_arkanoid`) y ejercita sprites con assets, animación, `Projectiles`, `SpriteLayer`, `Collision::resolve`, fondo bitmap restaurado por regiones, `Screen::bitmap` con `source_y` y salida ordenada con `request_stop()`.

```bash
bash ./tools/build/build-demo.sh games/701_pong --debug
bash ./tools/build/build-demo.sh games/701_pong --release
bash ./tools/run/run-demo.sh games/701_pong --config A500_release --wait-ms 1200 --settle-ms 4200 --screenshot out/tmp/701_pong_play.png
node tools/check/api-contract.mjs games/701_pong/src
node tests/contract/api_v1/run.mjs
```

## Controles

- **Pad 0 / pad 1 / teclado**: `Up`/`Down` o `key_held` mueven la pala derecha (también ratón en `mouse.dy`).
- **Fuego / Return / clic izquierdo**: dispara bolt desde la pala derecha; la IA también dispara.
- **Fuego / Return / cualquier pulsación**: inicia la partida desde el título y vuelve al título desde game over.
- **Escape**: sale ordenadamente con `app.request_stop()`.
- **Auto-demo**: tras entrar en juego, si no hay entrada humana la pala derecha sigue la bola con zona muerta y la IA también; cualquier dirección, fuego o ratón toma el control. La IA izquierda tiene 24 px de pala y 3 vidas el jugador (pips sprite).

## Implementación D

- **Fondo bitmap estático** (`bg`, 320×256×4) generado proceduralmente con estrellas, nebulosas, planeta y horizonte neón; se dibuja una vez con `Screen::bitmap`. Las cajas de palas/bola/bolts se restauran con `Screen::bitmap(..., source_y)` (un blit interleaved para todos los planos), por lo que no hay copias de pantalla completa ni borrados con huecos.
- **Sprites animados**: bola 8×8 con 4 frames (`eng::Anim`, 4 ticks/frame), palas cian/naranja 16×24 con frame de golpe, bolts 8×4 con 2 frames; `SpriteLayer` dibuja los bolts activos.
- **Disparos**: `eng::Projectiles` (pool fijo de 32) con `spawn`/`step`/`release`; colisiones bolt-bola (invierte la bola y ajusta `vy`), bolt-pala (aturde y bloquea seguimiento de la IA o del jugador).
- **Física**: posición Q8 (256 = 1 px), `Collision::resolve` para muros y palas, rebote por ángulo según punto de impacto (7 direcciones Q8) más la velocidad vertical de la pala, `vy` mínimo en impactos planos para evitar rallies horizontales.
- **Sin assets binarios versionados**: `assets/gen-assets.mjs` + manifiesto de 6 assets + `prebuild.sh`; el bootstrap generado registra los blobs (`eng_game_register_assets`).

## Estado y pendientes

- Builds debug/release OK; `api-contract` limpio; `analyze-fps` 20 s **PASS 49,92 fps mediana, 6/6 ventanas, dispersión 0,80**; secuencia+VLM/motion-audit PASS; tamaño release ~281 KB (< 550 KB).
- **No incluye scroll/DPF de fondo**: las copias bitmap de pantalla completa por frame costaban >400k ciclos (17 fps) y las estrellas como objetos sueltos bajaban a ~40 fps; el fondo estático con restauración por regiones es la solución actual. El scroll de fondo real (DPF/hardware fine scroll) queda para el host de escenario (`run_stage_game` con `BackgroundLayer`) o una futura ruta D de scroll.
- Los disparos no se disparan en auto-demo para no comprometer el presupuesto de 50 fps; se activan con fuego/Return/clic humano y se validan en contrato (`projectiles.cpp`).
