# Demo 227: nivel G1.1 con colisi?n y navegaci?n por tiles

Nivel de plataformas para A500/OCS que usa el API de niveles del engine: `TileFlagView`, `TileBoxQuery`, `OneWayTileQuery`, `MovingPlatform`, `KinematicBody`/`move_kinematic_axes` y `TileNavGrid` (A*). La nave jugadora, el enemigo y la plataforma m?vil son sprites hardware; el fondo es un bitmap de 2 planos generado en Chip una sola vez.

## Ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --keep-running
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release --json
```

## API usada

- Flags: `TileFlag::Solid`, `OneWay`, `Ladder`, `Hazard` en `TileFlagView`.
- Colisi?n: `move_kinematic_axes` con `solid_x` (s?lidos + plataforma) y `solid_y` (s?lidos + `OneWayTileQuery` + plataforma); `MovingPlatform::step()` devuelve `dx/dy` y arrastra al jugador apoyado.
- Navegaci?n: `TileNavGrid<32,16>::find_path` sobre la m?scara de s?lidos; el enemigo sigue `g_path` en bucle y usa `cell_x/cell_y`.
- Render: `SpriteDirector` + `refresh_positions` + `HwSpriteWriter<4>`/`<2>`, HUD `HostHud` con tick cada frame y dibujo cada 8.

## Rendimiento medido

```text
227_platform_nav_level/A500_release | emulado=49.82 fps | host=49.80 fps | 142384 ciclos/frame (1.004 campos/frame)
```

Ver `VALIDATION.md` y `src/VISION.md`.
