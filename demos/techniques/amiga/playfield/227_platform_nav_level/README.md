# Demo 227: nivel G1.1 con colisión, interacción y navegación por flujo

Nivel de plataformas para A500/OCS que usa el API de niveles del engine: `TileFlagView`, `TileBoxQuery`, `OneWayTileQuery`, `MovingPlatform`, `KinematicBody`/`move_kinematic_axes` y `TileNavGrid` (`build_flow`, `flow_target`, `index_at_pixel`). El jugador, dos enemigos y la plataforma móvil son sprites hardware; el fondo es un bitmap de 2 planos en Chip que se modifica al romper bloques y recoger monedas.

## Ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --keep-running
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release --json
```

## Controles

- **Automático:** el jugador corre, invierte al chocar y salta cada 28 frames; recoge monedas y puede romper bloques.
- **Joystick (puerto 0):** izquierda/derecha mueven, fuego o arriba saltan; cualquier entrada manual toma el control 150 frames y luego vuelve al modo automático. Con left+right simultáneos (lectura idle del puerto) se ignora la dirección.
- HUD de host: `AUTO/MAN COINS x/4 BRK y FLOW 2E HAZ=...`.

## API usada

- Flags: `TileFlag::Solid`, `OneWay`, `Ladder`, `Hazard`, `Breakable` en `TileFlagView`.
- Colisión: `move_kinematic_axes` con `solid_x` (sólidos + plataforma) y `solid_y` (sólidos + `OneWayTileQuery` + plataforma); `MovingPlatform::step()` devuelve `dx/dy` y arrastra al jugador apoyado.
- Interacción: bloques `Breakable` golpeados desde abajo se eliminan de flags, colisión y bitmap; monedas recogibles limpian su celda y suman marcador.
- Navegación: campo de flujo compartido con `TileNavGrid::build_flow`; cada enemigo usa `index_at_pixel` + `flow_target` + `ai::flow_next`.
- Render: `SpriteDirector` + `refresh_positions` + `HwSpriteWriter<4>`/`<2>`, HUD `HostHud` con tick cada frame y dibujo cada 16.

## Rendimiento medido

```text
227_platform_nav_level/A500_release | emulado=49.38 fps | host=49.32 fps | 143660 ciclos/frame (1.013 campos/frame)
```

Ver `VALIDATION.md` y `src/VISION.md`.
