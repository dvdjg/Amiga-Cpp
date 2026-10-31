# HOST-509: `StaticObjectLayer`

Valida `engine/include/eng/map/static_object_layer.hpp`, la política que decide cuándo hay que repintar la capa de props estáticos de un mapa al mover la cámara o el anillo.

## Qué comprueba

1. La caché arranca vacía (`redraw_needed`).
2. `same_view` reconoce la misma cámara/ring y detecta cambios de `viewport_x`, `target_width` y del resto de campos de `MapSpriteView`.
3. `invalidate()` fuerza el siguiente pase.
