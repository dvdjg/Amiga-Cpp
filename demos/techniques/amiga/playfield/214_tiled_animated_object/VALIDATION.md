# Validación 214 - Objetos animados Tiled genéricos

## Estado

**Prototipo funcional.** La demo abre Beginning Fields con el bundle de la 207, selecciona el grupo fusionado por `collect_animated_objects` y dibuja el objeto (fogata) sobre el fondo horneado. El HUD confirma `O=1` y la parada de fogata (`DEMO_TOUR_STOP=2`) muestra `F104 49.9FPS` en la captura final. La visita completa mide 32,36 fps de media global por las ventanas de arranque; las ventanas útiles están en 40–48 fps.

## Medidas

- `A500_debug`, visita completa: **32,36 fps**, 219.218 ciclos/frame, 1,545 campos/frame; primeras ventanas 0/10,6 por el arranque y después 36,8–47,8.
- `A500_demo_tour_stop2_debug`: HUD `F104 49.9FPS`, fogata centrada y `O=1`.
- La capa de objeto usa la geometría del grupo (`pixel_width`/`pixel_height`); no hay una constante 32×32 en la selección.

## Validación visual

- Captura de la parada de fogata: `out/verify/214_fire.png`.
- Secuencia de 6 frames cada 400 ms; el frame-diff de la región de llamas da ~900–1.100 px entre frames consecutivos.
- La consulta amplia a Ollama describe la escena como coherente y sin huecos ni píxeles negros, pero da falso negativo sobre la animación de la llama de 16 px; el frame-diff y el recorte de la región son la evidencia de movimiento.
- En la visita completa la fogata puede quedar fuera del encuadre; la parada `DEMO_TOUR_STOP=2` es la captura de referencia.

## Algoritmo e integración pendiente

`engine/include/eng/field/tile_visibility_index.hpp` implementa el índice de celdas por tile con ventana incremental, wrap, refresco de `ring_y` en movimientos sub-tile y comparación contra barrido completo (`HOST-517`). `engine/include/eng/field/animated_object.hpp` implementa la selección genérica de grupos fusionados y se prueba en `HOST-518`.

La conexión del índice al renderer de la 214 se midió y se retiró: la primera integración directa añadía ~0,9 M ciclos/frame. El siguiente paso es actualizar la tabla de visibilidad por franjas de tile y refrescar solo las celdas que siguen visibles, en vez de reconstruir la ventana completa en cada frame. Hasta entonces, el índice queda como módulo probado y la demo usa el camino de objetos genéricos.

## Deuda

- Conectar `TileVisibilityIndex` al parche de capas vivas con un presupuesto de franja.
- Añadir una segunda animación fusionada de tamaño distinto al mapa de prueba para validar la genericidad visual, no solo HOST-518.
- Repetir la pasada canónica de visión con la cámara centrada en el objeto.
