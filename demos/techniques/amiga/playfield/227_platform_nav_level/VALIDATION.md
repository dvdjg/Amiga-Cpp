# Validación — 227 nivel G1.1 con colisión, interacción y flujo

## Build y ejecución

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --settle-ms 1500 --sequence-frames 4 --sequence-interval-ms 500 --screenshot out/check227.png
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release
```

Build OK; `run-demo` termina en `ok` con READY (`detail=0x22700`).

## Rendimiento

```text
[fps] 227_platform_nav_level/A500_release | emulado=49.57 fps | host=49.53 fps | 143094 ciclos/frame (1.009 campos/frame) | por ventana=49.5/49.9/49.9/49.1/49.5/49.5/49.5/49.5 | detail=0x22700
```

`HostHud` usa `tick` cada frame y `draw` cada 16 frames. Sin trabajos de Blitter; DMA de 2 planos + 4 entidades HW (7 placements) y Copper.

## Cobertura funcional

- Colisión del jugador con suelo/bloque sólido, one-way, plataforma móvil y límites `320x208`; `HOST-524` cubre `move_kinematic_axes`, `OneWayTileQuery`, `MovingPlatform` y jinete.
- Interacción: bloques rompibles (`TileFlag::Breakable`) golpeados desde abajo desaparecen de flags, colisión y bitmap; monedas recogibles limpian su tile y actualizan el contador. Captura tardía (`F361`) confirma `BRK 1` y bloques/estado coherentes.
- Navegación: dos enemigos comparten el campo de flujo de `build_flow` hacia `(17,11)` y avanzan con `index_at_pixel`/`flow_target`/`flow_next`; `HOST-535` cubre `build_flow`, `flow_next`, `TileNavGrid::find_path`, margen de agente y flags.
- Arte con `HwSpriteWriter<4>` (jugador y enemigos) y `<2>` (plataforma).

## Revisión visual

- Captura y secuencia de 4 frames: cielo estrellado, suelo/bloque sólido, dos one-way cian, escaleras, pinchos, monedas, dos bloques rompibles amarillos, barra móvil y dos enemigos visibles; jugador sobre el nivel y HUD `227 PLATFORM NAV LEVEL V1.0.xxxx | F... fps | COINS x/4 BRK y FLOW 2E HAZ=...`.
- Captura tardía a 7 s confirma progreso (`BRK 1`, enemigos desplazados hacia la meta, jugador saltando).
- `vision-final` (Ollama) revisa la secuencia de 4 frames; se revisa además zoom 2x.

## Pendiente conocido

Nivel fijo sin scroll, sin bloques interactivos tipo power-up ni audio; el jugador automático no siempre recoge todas las monedas.
