# 701 - pong: intención detallada

## Qué hace

PONG para A500/OCS escrito solo con el contrato D (`#include <eng/api/game_api.hpp>`): escena de título con `PONG 701` y `PRESS FIRE`, escena de juego con dos palas verticales, bola con rebote y ángulo por punto de impacto, vidas del jugador (3 pips), IA de la pala izquierda y game over con retorno al título. Es un juego real de segunda generación para validar que el contrato D sirve fuera de `700_arkanoid`.

## Qué pretende demostrar

1. **Segundo consumidor D-only real**: compila y corre usando únicamente `game_api.hpp` y `eng::run_game(game, display)`, sin `eng/api/api.hpp`, backend, memoria, Copper, Blitter ni `FramePlan` en el juego.
2. **Escenas D**: `push_scene`, `set_scene` y `update`/`render` con `auto& app` gobiernan título → juego → game over → título.
3. **Colisión de juego**: `Collision::resolve` separa la bola de muros y palas y calcula el rebote; la lógica de vidas y reinicio es del juego.
4. **Entrada D**: pads, ratón (`mouse.dy`), teclado (`Up`/`Down`, `Return`, `Escape`), flancos y `any_pressed` para confirmar título/game over.
5. **Salida ordenada**: `Escape` llama `app.request_stop()` y deja que `run_game` cierre el bucle.

## Elementos en pantalla

- **Fondo**: azul oscuro uniforme (índice 0 de la paleta).
- **Título**: bloque cian y textos `PONG 701` / `PRESS FIRE` en blanco; avanza por fuego/tecla o a los 300 frames.
- **Juego**: pala izquierda cian controlada por IA, pala derecha naranja controlada por el jugador, bola blanca de 8×8, texto `PONG` y pips naranjas de vidas (3, 2, 1) arriba a la derecha.
- **Game over**: bloque rojo y textos `GAME OVER` / `PRESS FIRE`; vuelve al título por fuego/tecla o a los 400 frames.

## Evolución temporal

- El título es estático tras dos frames (limpieza/relleno y textos por palabras) y cambia de escena al pulsar o vencer el temporizador.
- En juego, la bola avanza a 2 px/frame en X y ±1..2 px/frame en Y, rebota en los muros superior/inferior y en las palas (el ángulo depende del punto de impacto); cada fallo del jugador resta una vida y reposiciona la bola en el centro.
- Al llegar a 0 vidas se pasa a game over; desde ahí se vuelve al título sin salir del `run_game`. El HUD estático no parpadea; los objetos se limpian por caja anterior antes de redibujarse.
