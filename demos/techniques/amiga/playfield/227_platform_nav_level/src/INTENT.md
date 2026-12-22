## Qué hace

Demo 227: nivel de plataformas de **640×256 con scroll horizontal** (ventana 320×256) para A500/OCS, con colisión por tiles, plataformas de un solo sentido, plataforma móvil, escaleras y pinchos como flags semánticos, bloques rompibles al golpear desde abajo, monedas recogibles y dos enemigos que siguen campos de flujo por pantalla. El jugador es un `KinematicBody` con gravedad y salto automáticos que usa `move_kinematic_axes` con consultas separadas por eje.

## Qué pretende demostrar

Que el API de niveles del engine es consumible sin lógica de género dentro del motor: `TileFlagView` (solid/one-way/ladder/hazard/breakable), `TileBoxQuery` + `OneWayTileQuery`, `MovingPlatform` con arrastre, `TileNavGrid::build_flow` + `flow_target`/`index_at_pixel` para varios agentes y `HwSpriteWriter` para arte hardware. Presupuesto: ~50 fps PAL con HUD de host y sin trabajos de Blitter.

## Elementos en pantalla

Fondo de 2 planos en Chip con cielo estrellado, suelo y bloque sólido de ladrillo, dos plataformas one-way cian, dos escaleras amarillas, pinchos, cuatro monedas, dos bloques rompibles amarillos y una barra de plataforma móvil. Sobre él se mueven cuatro entidades hardware: nave jugadora y dos enemigos (pares attached de 4 planos) y plataforma móvil (sprite simple).

## Evolución temporal

El jugador corre a 2 px/frame, invierte dirección al tocar paredes o al chocar, salta cada 56 frames apoyado y es arrastrado por la plataforma móvil cuando está encima. Al golpear un bloque rompible desde abajo lo elimina del bitmap, de la colisión y de la máscara de navegación; las monedas desaparecen al tocarlas. Los dos enemigos consultan el mismo campo de flujo hacia la celda (17,11), avanzan 2 px/frame hacia la siguiente celda y se reinician tras una pausa al llegar. El HUD de host muestra nombre, versión, frame, fps, monedas, bloques rotos y estado de peligro.
