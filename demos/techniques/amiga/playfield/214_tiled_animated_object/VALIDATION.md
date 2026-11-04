# Validación 214 - Objetos animados Tiled genéricos

## Estado

**Funcional y validada en el alcance probado.** La demo abre Beginning Fields, selecciona el grupo fusionado por `collect_animated_objects` y dibuja el objeto (fogata) sobre el fondo horneado. `XLimitedPlayfield` construye `m_anim_visible` desde `TileVisibilityIndex` mediante `rebuild_anim_visible_indexed`; el barrido completo queda como fallback.

HUD de la visita completa: `V=16 Q=294 R=20 O=1`, cámara `X=104 Y=120`. En la parada de fogata el objeto es un BOB y la tabla de tiles puede quedar sin celdas en esa ventana; `O=1` sigue siendo la señal del objeto.

## Medidas

- `A500_debug`, visita completa: **29,43 fps**, 241.052 ciclos/frame, 1,699 campos/frame; primeras ventanas 0/2,4 por el arranque y después 32,6–44,4.
- `A500_demo_tour_stop2_debug`: **49,96 fps** estables, 141.986 ciclos/frame, 1,001 campos/frame; ventanas 49,5–50,3.
- HOST-517: índice incremental contra barrido completo, 2.048 celdas, mapa 128×128, wrap y movimiento sub-tile.
- HOST-518: grupos fusionados de 32×32, 48×16 y 16×32, modos opaco/enmascarado y truncado.
- `verify.mjs` de la 207 pasa completo con el índice conectado en `XLimitedPlayfield`: humo/scroll, stop0, agua, esquina, fuego y coberturas.

## Validación visual

- Capturas: `out/verify/214_fire.png` y `out/verify/214_index_stop2.png`.
- Secuencia de 6 frames cada 400 ms en `DEMO_TOUR_STOP=2`; el frame-diff de la región de llamas da ~900–1.100 px entre frames consecutivos.
- La consulta amplia a Ollama describe la escena como coherente y sin huecos ni píxeles negros, pero da falso negativo sobre la animación de la llama de 16 px; el frame-diff y el recorte de la región son la evidencia de movimiento.
- En la visita completa la fogata puede quedar fuera del encuadre; `DEMO_TOUR_STOP=2` es la captura de referencia.

## Deuda

- Añadir una segunda animación fusionada de tamaño distinto al mapa de prueba para validar la genericidad visual, no solo HOST-518.
- Repetir la validación canónica de visión con la cámara centrada en el objeto.
- El índice cae al barrido completo si se supera `MaxVisibleTiles` o el animador no está configurado; el fallback conserva el contrato.
