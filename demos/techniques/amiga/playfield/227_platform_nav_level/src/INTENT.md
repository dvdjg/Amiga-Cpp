## Qu? hace

Demo 227: nivel de plataformas 320x256 para A500/OCS con colisi?n por tiles, plataformas de un solo sentido, una plataforma m?vil, escaleras y pinchos como flags sem?nticos, y un enemigo que recorre una ruta A* calculada con `TileNavGrid`. El jugador es un `KinematicBody` con gravedad y salto autom?ticos que colisiona con s?lidos, one-way y la plataforma m?vil; el movimiento usa `move_kinematic_axes` con consultas separadas por eje.

## Qu? pretende demostrar

Que la infraestructura de navegaci?n y colisi?n del engine ya es consumible desde una demo real sin l?gica de g?nero dentro del motor: `TileFlagView` (solid/one-way/ladder/hazard), `TileBoxQuery` + `OneWayTileQuery`, `MovingPlatform` con arrastre de jinete, `TileNavGrid::find_path` (A*) y sprites hardware con `HwSpriteWriter`. El presupuesto es 50 fps PAL con HUD de host y sin trabajos de Blitter.

## Elementos en pantalla

Fondo de 2 planos en Chip con cielo estrellado, suelo y bloque s?lido de ladrillo, dos plataformas one-way cian, dos escaleras amarillas, pinchos de peligro, cuatro monedas y una barra de plataforma m?vil. Sobre ?l se mueven tres entidades hardware: nave jugadora (par attached de 4 planos), enemigo con alas separadas (par attached) y plataforma m?vil (sprite simple).

## Evoluci?n temporal

El jugador corre a 2 px/frame, invierte direcci?n al tocar paredes, salta cada 56 frames apoyado o al chocar, y es arrastrado por la plataforma m?vil cuando est? encima. La plataforma rebota entre x=96 y x=184 cada frame. El enemigo recorre en bucle la ruta A* de la celda (2,11) a la (17,11) rodeando el bloque s?lido, movi?ndose 2 px/frame hacia cada centro de celda. El HUD de host muestra nombre, versi?n, frame, fps y estado de peligro.
