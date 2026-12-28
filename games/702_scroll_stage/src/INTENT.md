# 702 - scroll stage: intención detallada

## Qué hace

Escena de escenario D para A500/OCS que muestra un fondo synthwave de 640×256 (cielo estrellado con planeta y sol rayado, cordilleras, mar con rejilla neón) desplazándose horizontalmente con la cámara del motor de escenario. El juego declara una `eng::BackgroundLayer` y mueve `scroll_x` en ping-pong entre 0 y 320 px (la ventana visible es de 320 px); el host `run_stage_game` materializa la capa en `BitmapStage`/`FlatScrollLayer`, actualiza la cámara y compone la copperlist con scroll hardware.

## Qué pretende demostrar

1. **Ruta D de escenario real**: `eng::run_stage_game(game, display)` + `eng::BackgroundLayer` + `eng::StageSurface` son suficientes para un fondo con scroll continuo sin usar `Screen`, `FramePlan`, Copper ni Blitter en el código del juego.
2. **Scroll hardware sin copias de pantalla completa**: a diferencia de `Screen::bitmap` por frame en el camino planar (que costaba >400k ciclos/frame en A500), `FlatScrollLayer` mueve la cámara con doble buffer y cambios de punteros/Copper; el juego no encola trabajo de blit por frame.
3. **Assets procedurales por manifiesto D**: `assets/gen-assets.mjs` genera `bg.bpl` (640×256×3 interleaved) y `prebuild.sh` regenera el manifiesto/bootstrap; el juego solo usa `app.assets().bitmap("bg")`.
4. **Entrada y salida D**: `input()` fija dirección/velocidad con flechas/pads y `Escape` llama `app.request_stop()`.

## Elementos en pantalla

- **Cielo**: bandas dithered azul noche/indigo, ~260 estrellas cian/amarillo/violeta, planeta con anillo a la izquierda (color cian/indigo/amarillo) y sol naranja rayado en el horizonte derecho.
- **Cordilleras**: dos siluetas onduladas azul/indigo/violeta y gris.
- **Mar**: franja inferior oscura con rejilla turquesa/cian en perspectiva y líneas horizontales de horizonte.
- **Overlay de host**: nombre `SCROLL STAGE 702 v1.1`, contador de frames y FPS en la esquina superior izquierda (compuesto por el host, no por el juego).

## Evolución temporal

- Al entrar, la cámara arranca en `scroll_x = 0` y avanza 1 px/frame hacia la derecha (el paisaje se desplaza hacia la izquierda). En los extremos 320/0 invierte la dirección (ping-pong) para recorrer las dos mitades del mundo de 640 px.
- Flechas izquierda/derecha o pads invierten la marcha; flecha arriba/abajo cambian la velocidad entre 1 y 2 px/frame. La cámara se satura en 0..320 y el host aplica `set_camera(scroll_x, 0)` en el mismo frame.
- `Escape` pide terminar el bucle; el host realiza la salida ordenada y devuelve el control a AmigaDOS.
