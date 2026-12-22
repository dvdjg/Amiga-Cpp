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
- HUD de host compacto: `AUTO/MAN Cx/4 By SFX a/2 Nn MXc [HAZ]` (monedas, bloques, voces activas, SFX disparados y contador de interrupciones del mixer).

## SFX con presupuesto de voces

`eng::audio::SfxMixer` se inicializa tras el takeover del display con dos muestras cuadradas en Chip (moneda 256 B, rotura 512 B). `trigger_sfx()` mantiene como maximo **2 voces de juego** activas; si ambas estan ocupadas roba por turnos la mas antigua. La captura tardia a 9 s muestra `C2/4 B0 SFX0/2 N2`: dos monedas recogidas y dos SFX disparados.

## API usada

- Flags: `TileFlag::Solid`, `OneWay`, `Ladder`, `Hazard`, `Breakable` en `TileFlagView`.
- Colisión: `move_kinematic_axes` con `solid_x` (sólidos + plataforma) y `solid_y` (sólidos + `OneWayTileQuery` + plataforma); `MovingPlatform::step()` devuelve `dx/dy` y arrastra al jugador apoyado.
- Interacción: bloques `Breakable` golpeados desde abajo se eliminan de flags, colisión y bitmap; monedas recogibles limpian su celda y suman marcador.
- Navegación: campo de flujo compartido con `TileNavGrid::build_flow`; cada enemigo usa `index_at_pixel` + `flow_target` + `ai::flow_next`.
- Scroll: `FlatScrollPlayfield` con mundo **640×256**, 2 planos **interleaved** y `XlimitedDisplayComposer` (`map_flat_scroll` + `set_sprite_placements` + `patch/install`); la cámara sigue al jugador entre x=1 y x=320 sin blits por frame.
- Render: `SpriteDirector` + `refresh_positions` + `HwSpriteWriter<4>`/`<2>`; HUD de juego con `eng::hud::HudStrip` (2 planos, 640x48 para compartir layout/BPLMOD con el mundo) compuesto como `OverlayZone` de la franja inferior (208+48=256 líneas), con marcador (`SCORE`), `COINS` y `BRK` en glifos Font8; HUD de host `HostHud` con tick cada frame y dibujo cada 16.

## Rendimiento medido

```text
227_platform_nav_level/A500_release | emulado=49.53 fps | host=49.48 fps | 143232 ciclos/frame (1.010 campos/frame) | escena estable 2e2716f5 (HUD eng::hud pendiente de reintegrar)
```

Ver `VALIDATION.md` y `src/VISION.md`.
