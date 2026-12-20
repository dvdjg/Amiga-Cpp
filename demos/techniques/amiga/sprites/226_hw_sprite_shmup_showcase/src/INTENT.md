## Qué hace

Demo 226: escena de shooter automática sobre Amiga A500/OCS que mueve una nave jugadora, dos cazas enemigos y dos proyectiles con patrones continuos de barrido y ráfagas. La nave jugadora y los enemigos son sprites hardware de cuatro planos (*attached pair*, 15 colores); los proyectiles son sprites hardware simples de dos planos. Todo el movimiento se actualiza cada frame con tablas de seno y coordenadas enteras, sin trabajos de Blitter.

## Qué pretende demostrar

Que el camino de sprites hardware de `SpriteDirector` puede sostener una escena de juego a 50 fps PAL reales usando `refresh_positions()` tras el `emit` inicial, sin recomponer canales, paletas ni placements cada frame. También demuestra un fondo OCS de dos planos con campo de estrellas, nebulosa Tramada con Bayer 4x4 y paleta ciclada por Copper sin consumir CPU de blitter, dejando el presupuesto de color y contraste reservado a los sprites.

## Elementos en pantalla

- Fondo de 320x256 en dos planos: gradiente de nebulosa azul/púrpura con dithering ordenado Bayer 4x4, 140 estrellas blancas (algunas con cruz) y paleta animada lentamente por Copper.
- Nave jugadora: sprite hardware *attached* de 16x16 y 4 planos, con forma de punta y alas separadas, colores blanco/cian/azul/púrpura.
- Dos cazas enemigos: sprites hardware *attached* de 16x16 y 4 planos, con alas laterales separadas y núcleo central, moviéndose en seno horizontal y caída vertical continua.
- Dos proyectiles: sprites hardware simples de 16x16 con núcleo estrecho, disparados desde la nave jugadora en dos columnas.

## Evolución temporal

La nave jugadora barre horizontalmente con una seno de periodo 64 frames y una oscilación vertical suave. Los enemigos descienden a 2 px/frame con desfase de 120 frames entre ambos y oscilan ±120 px en horizontal. Los proyectiles suben a 7 px/frame, se reinician a la altura de la nave y heredan su posición horizontal al dispararse, formando dos columnas continuas. La paleta de fondo cambia de tono cada 4 frames; los sprites permanecen con colores brillantes estáticos para conservar el contraste.
