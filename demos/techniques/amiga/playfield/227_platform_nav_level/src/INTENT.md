## Qué hace

Demo 227: nivel de plataformas 320x256 para A500/OCS con colisión por tiles, plataformas de un solo sentido, una plataforma móvil, escaleras y pinchos como flags semánticos, y un enemigo que recorre una ruta A* calculada con `TileNavGrid`. El jugador es un `KinematicBody` con gravedad y salto automáticos que colisiona con sólidos, one-way y la plataforma móvil; el movimiento usa `move_kinematic_axes` con consultas separadas por eje.

## Qué pretende demostrar

Que la infraestructura de navegación y colisión del engine ya es consumible desde una demo real sin lógica de género dentro del motor: `TileFlagView` (solid/one-way/ladder/hazard), `TileBoxQuery` + `OneWayTileQuery`, `MovingPlatform` con arrastre de jinete, `TileNavGrid::find_path` (A*) y sprites hardware con `HwSpriteWriter`. El presupuesto es 50 fps PAL con HUD de host y sin trabajos de Blitter.

## Elementos en pantalla

Fondo de 2 planos en Chip con cielo estrellado, suelo y bloque sólido de ladrillo, dos plataformas one-way cian, dos escaleras amarillas, pinchos de peligro, cuatro monedas y una barra de plataforma móvil. Sobre él se mueven tres entidades hardware: nave jugadora (par attached de 4 planos), enemigo con alas separadas (par attached) y plataforma móvil (sprite simple).

## Evolución temporal

El jugador corre a 2 px/frame, invierte dirección al tocar paredes, salta cada 56 frames apoyado o al chocar, y es arrastrado por la plataforma móvil cuando está encima. La plataforma rebota entre x=96 y x=184 cada frame. El enemigo recorre en bucle la ruta A* de la celda (2,11) a la (17,11) rodeando el bloque sólido, moviéndose 2 px/frame hacia cada centro de celda. El HUD de host muestra nombre, versión, frame, fps y estado de peligro.
