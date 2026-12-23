# Demo 227: nivel G1.1 con colisión, interacción, navegación y HUD delta (fachada `App`)

Nivel de plataformas para A500/OCS escrito sobre la **fachada de juego**: `eng::amiga::run_demo` + `App`, `eng::BitmapStage` (planner §7: estrategia `Single`, mundo bitmap 640×256 con cámara, compositor de doble buffer y **HUD overlay** de 48 líneas), `SpriteDirectorPass` (actores HW) y `eng::hud::HudTextRow` (HUD incremental). La lógica usa el API de niveles del engine: `TileFlagView`, `TileBoxQuery`, `OneWayTileQuery`, `MovingPlatform`, `KinematicBody`/`move_kinematic_axes` y `TileNavGrid` (`build_flow`, `flow_target`, `index_at_pixel`). El jugador, dos enemigos con paletas distintas (violeta/verde) y la plataforma móvil son sprites HW; el fondo es un bitmap de 2 planos en Chip con paisaje procedural (cielo de atardecer, sol, sierras, estrellas), tiles texturizados y monedas que se restauran al fondo al romper/recoger.

> **Estado de validación: VERIFICADA (2026-12-23)** en contrato técnico, rendimiento y atractivo visual (VLM + inspección/zoom): rediseño de arte revisado y mediana **49,10 fps PASS** con audio y HUD. Ver `VALIDATION.md` y `src/VISION.md`.

## Ejecutar

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --keep-running
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release --json
```

## Controles

- **Automático:** el jugador corre, invierte al chocar y salta cada 28 frames; recoge monedas y puede romper bloques.
- **Joystick (puerto 0):** izquierda/derecha mueven, fuego o arriba saltan; cualquier entrada manual toma el control 150 frames y luego vuelve al modo automático. Con left+right simultáneos (lectura idle del puerto) se ignora la dirección.
- HUD de host compacto: `AUTO/MAN Cx/8 By SFX a/2 Nn MXc [HAZ]` (monedas, bloques, voces activas, SFX disparados y contador de interrupciones del mixer).

## HUD de juego (delta en el engine)

La franja inferior (640×48, 2 planos, misma geometría que el mundo para compartir `BPLMOD`) se compone como `OverlayZone` del compositor a través de `BitmapStage::hud()`. En `init` se pintan una vez la línea y las etiquetas (`SCORE/COINS/BRK`) con `HudStrip::apply`; los valores se actualizan con tres `eng::hud::HudTextRow<8>` (x alineada a 16: 16/128/240, y=24) que repintan **solo las celdas de 16 px cuyo par de glifos cambia** (`DiffText` sobre `draw_text_words`). No se limpia ni se repinta la franja por evento: medido en el hilo, un `HudStrip::clear()+apply()` completo costaba ~1,4 M ciclos; con `HudTextRow` + `clear` directo O(bytes) la mediana se mantiene en **49,10 fps PASS**.

## SFX con presupuesto de voces

El mixer es el del backend (`app.audio()`, inicializado con `app.audio_init()` tras el takeover de la capa). Las dos muestras cuadradas viven en bloques Chip de `app.game_assets().create<eng::AudioTag>` (moneda 256 B, rotura 512 B). `trigger_sfx()` mantiene como máximo **2 voces de juego** activas (roba por turnos la más antigua si ambas están ocupadas) y publica `MX` con el contador de interrupciones del mixer. La captura tardía a 3 s muestra `AUTO C2/8 B0 SFX0/2 N2 MX162` con el HUD ya sobre delta.

## API usada

- **Arranque y capa**: `eng::amiga::run_demo` + `GameDisplay`; el `App` posee el escenario en `app.bitmap_stage()` (config()/hud_config() y `begin(app, ScenePlan)`, estrategia `Single`; `FlatScrollLayer` interna reserva bitmap+HUD, inicia el compositor y hace takeover; `frame` publica placements y compone/instala). El juego conserva un `Ref` observador y no nombra `XlimitedDisplayComposer`, `FlatScrollLayer`, `configure_memory`, `Block<PlaneTag>` ni `takeover`.
- **Sprites**: `SpriteDirector` + `SpriteDirectorPass` registrado con `app.add_sprite_pass` (el `App` emite/refresca antes de la capa y publica placements en la capa); arte con `HwSpriteWriter<4>` (jugador y dos enemigos con paletas diferenciadas) y `<2>` (plataforma); **animación multipose** de 2 frames por actor (`Animation` + `frame_stride`, tick cada 8 frames) refrescada por `refresh_positions` sin reemitir canales.
- **HUD**: `HudStrip::apply` (estático) + `HudTextRow` (valores por delta); `HUD de host` con `HostHud` (`tick` cada frame, `draw` cada 256 frames por DT-052).
- **Flags/colisión/navegación**: `TileFlagView`, `TileBoxQuery`, `OneWayTileQuery`, `move_kinematic_axes`, `MovingPlatform::step()` con arrastre, `TileNavGrid::build_flow` + `index_at_pixel`/`flow_target`; bloques `Breakable` y monedas limpiadas en flags y bitmap (contenido del nivel). **Rampas inclinadas** en columnas 8-9 y 26-27: `g_slopes` guarda el medio tile y `snap_to_slope_surface` apoya el cuerpo en la superficie por columna (subir/bajar sin tratar la celda como caja).
- **Audio**: `app.audio_init()`, `app.audio().play_sfx(SfxSample, prioridad, Once)`, `stop_sfx`/`sfx_playing`, `sfx().reset_counter()`/`counter()`.

## Rendimiento medido

```text
227_platform_nav_level/A500_release | emulado=48.85 fps | host=48.79 fps | 145223 ciclos/frame (1.024 campos/frame) | mediana=49.10 fps (PASS) | detail=0x22700
```

Ver `VALIDATION.md` y `src/VISION.md`.
