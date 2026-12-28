# 701 - pong: intención detallada

## Qué hace

PONG para A500/OCS escrito solo con el contrato D (`#include <eng/api/game_api.hpp>`): título, partida con dos palas verticales, bola con rebote angular, vidas del jugador (3 pips sprite), IA de la pala izquierda, disparos con pool fijo y game over. En auto-demo (sin entrada humana) las dos palas siguen la bola con zona muerta para que la secuencia sea reproducible; cualquier dirección, fuego, Return o movimiento de ratón desactiva el auto y da el control al jugador.

## Qué pretende demostrar

1. **Segundo consumidor D-only real** con assets procedurales: `app.assets().sprite("ball")`, `"paddle_cyan"`, `"paddle_orange"`, `"bolt"`, `"lives"` y `app.assets().bitmap("bg")`, sin include de manifiesto ni `INCBIN` en la lógica.
2. **Fondo bitmap restaurado por regiones**: `Screen::bitmap` con `source_y` y destino `h <= source.height` restaura las cajas de palas/bola/bolts desde `bg`; el fondo estático solo se copia una vez, manteniendo 50 fps y sin huecos.
3. **Animación y capas D**: `eng::Anim` (bola 4 frames, bolt 2 frames, 4/3 ticks por frame), `eng::Actor`/`eng::SpriteLayer` para bolts y `Screen::sprite` para palas/bola.
4. **Disparos con API D**: `eng::Projectiles` (pool de 32) con `spawn`/`step`/`release`; colisión de bolt con bola y palas usando `Collision::overlaps`.
5. **Rebotes más realistas**: posición Q8, tabla de 7 direcciones según el punto de impacto, suma de la velocidad vertical de la pala y `vy` mínimo en impactos centrados; muros con `Collision::resolve`.
6. **Salida ordenada**: `Escape` llama `app.request_stop()`; los disparos del jugador se activan con fuego/Return/clic.

## Elementos en pantalla

- **Fondo** (asset `bg` 320×256×4): cielo azul oscuro con ~200 estrellas de varios brillos, nebulosas por dithering, planeta rayado a la derecha y franja de horizonte con parrilla neón en la parte inferior.
- **HUD**: texto `PONG 701` (blanco, por palabras) arriba a la izquierda y sprite `lives` con 3/2/1/0 pips naranjas arriba a la derecha.
- **Palas**: sprites 16×24, cian (IA) a la izquierda (x=16) y naranja (jugador) a la derecha (x=288), con segundo frame de destello/aturdimiento.
- **Bola**: sprite 8×8 blanco/azul claro con 4 frames de remaches giratorios.
- **Bolt**: sprite 8×4 azul/amarillo (2 frames) que viaja de una pala a la otra; al impactar en la bola la invierte, al impactar en una pala la aturde.

## Evolución temporal

- Título: el jugador pulsa (o espera 120 frames) y pasa a juego; el fondo bitmap y el panel cian se pintan una vez y los textos por palabras en el frame siguiente.
- Juego: la bola avanza en Q8 (≈2,25 px/frame horizontal, `vy` según impacto), rebota en muros y palas; cada impacto en pala calcula ángulo por offset y añade la velocidad vertical de la pala; si el impacto es plano se impone un `vy` mínimo alterno. Los bolts agregados con `Projectiles` se mueven y se dibujan con `SpriteLayer`; los impactos con bola o pala los liberan.
- Cada frame se restauran del fondo `bg` solo las cajas previas de bola, palas y bolts movidos (sin copiar la pantalla completa), y se redibujan los sprites; los pips solo se redibujan cuando cambian las vidas.
- Al salir la bola por la derecha se resta una vida (o se pasa a game over con 0); al salir por la izquierda se reinicia el saque. Game over vuelve al título por fuego/tecla o a los 180 frames.
