## Qué hace

Demo 227: nivel de plataformas de **640×256 con scroll horizontal** (ventana de juego 320×208 + franja HUD de 48 líneas = 256) para A500/OCS, con colisión por tiles, plataformas de un solo sentido, plataforma móvil, escaleras y pinchos como flags semánticos, bloques rompibles al golpear desde abajo, monedas recogibles y dos enemigos que siguen campos de flujo por pantalla. El jugador es un `KinematicBody` con gravedad y salto automáticos que usa `move_kinematic_axes` con consultas separadas por eje. La escena se escribe con la fachada de juego: `run_demo` + `App`, `FlatScrollLayer` (mundo + compositor + HUD overlay), `SpriteDirectorPass` y `HudTextRow`.

## Qué pretende demostrar

Que el API de alto nivel es consumible por un juego de plataformas sin lógica de género dentro del motor ni plomería de display: `App`/capa de scroll (`FlatScrollLayer`) ocultan memoria, compositor y Copper; `SpriteDirectorPass` oculta la emisión/publicación de sprites HW; `TileFlagView` (solid/one-way/ladder/hazard/breakable), `TileBoxQuery` + `OneWayTileQuery`, `MovingPlatform` con arrastre, `TileNavGrid::build_flow` + `flow_target`/`index_at_pixel` resuelven el nivel; `HudTextRow` demuestra HUD incremental por diferencias en el engine (sin `clear()+apply()` por evento). Presupuesto: ~50 fps PAL con HUD y SFX de 2 voces. **Estado de atractivo: NO VERIFICADA** (arte provisional; pendiente rediseño visual).

## Elementos en pantalla

Mundo bitmap de 2 planos (4 colores) en Chip: cielo estrellado, suelo y bloques sólidos, cuatro plataformas one-way, cuatro escaleras, dos pinchos, ocho monedas y cuatro bloques rompibles; sobre él se mueven cuatro entidades hardware: jugador y dos enemigos (pares attached de 4 planos) y plataforma móvil (sprite simple de 2 planos). Franja HUD inferior de 640×48 (2 planos) con línea, etiquetas `SCORE`/`COINS`/`BRK` y valores de marcador (6 dígitos), monedas (2) y bloques (1), actualizados por delta. Overlay de host con nombre, versión, frame, fps y estado `AUTO/MAN Cx/8 By SFX a/2 Nn MXc [HAZ]`.

## Evolución temporal

El jugador corre a 2 px/frame, invierte dirección al tocar paredes o al chocar, salta cada 28 frames apoyado y es arrastrado por la plataforma móvil cuando está encima; la cámara lo sigue entre x=1 y x=320. Al golpear un bloque rompible desde abajo se elimina de flags, colisión y bitmap; las monedas desaparecen al tocarlas. Cada evento cambia el marcador y dispara un SFX (presupuesto de 2 voces): el HUD de juego repinta **solo las celdas de 16 px cambiadas** (`HudTextRow`), sin limpiar la franja. Los dos enemigos consultan el campo de flujo de su pantalla hacia la celda (17,11), avanzan 2 px/frame hacia la celda siguiente y se reinician tras una pausa al llegar. El HUD de host refresca cada 16 frames.
