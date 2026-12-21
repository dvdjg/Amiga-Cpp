# Validación — 227 nivel G1.1 con colisión y navegación

## Build y ejecución

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --settle-ms 1500 --sequence-frames 4 --sequence-interval-ms 500 --screenshot out/check227.png
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release
```

Build OK; `run-demo` termina en `ok` con READY (`detail=0x22700`).

## Rendimiento

```text
[fps] 227_platform_nav_level/A500_release | emulado=49.82 fps | host=49.80 fps | 142384 ciclos/frame (1.004 campos/frame) | por ventana=49.5/49.9/49.5/49.9/49.9/50.3/49.5/49.9 | detail=0x22700
```

`HostHud` se actualiza con `tick` cada frame y `draw` cada 8 frames (el cruce al host puede perder un VBlank). Sin trabajos de Blitter; solo DMA de 2 planos + 3 entidades HW (5 placements) y Copper.

## Cobertura funcional

- Colisión del jugador con suelo/bloque sólido, plataformas one-way (subir las atraviesa, caer aterriza), plataforma móvil y límites del mundo `320x208`; `HOST-524` cubre el contrato de `move_kinematic_axes`, `OneWayTileQuery`, `MovingPlatform` y jinete.
- Navegación del enemigo por A* sobre la máscara de sólidos rodeando el bloque `(2,11)→(17,11)`; `HOST-535` cubre `TileNavGrid::find_path`, margen de agente, `build_flow` y flags.
- Arte generado con `HwSpriteWriter<4>` (jugador y enemigo *attached*) y `<2>` (plataforma simple).

## Revisión visual

- Captura y secuencia de 4 frames: cielo estrellado, suelo/plataformas/escaleras/pinchos/monedas legibles, jugador sobre la zona de escaleras, enemigo a la derecha, barra móvil amarilla y bloque sólido; HUD `227 PLATFORM NAV LEVEL V1.0.xxxx | F... fps | NAV A* ONEWAY MPLAT ON_HAZ=...`.
- `vision-final` (Ollama) revisa la secuencia de 4 frames; se revisa además un zoom 2x para descartar sprites corruptos.

## Pendiente conocido

Nivel fijo sin scroll, monedas decorativas no recogibles, sin bloques interactivos/power-ups ni audio; el enemigo sigue A* directo (no `build_flow` todavía en la demo, aunque el adaptador está cubierto en HOST-535).
