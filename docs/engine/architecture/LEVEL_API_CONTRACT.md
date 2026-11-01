# Contrato estable de `eng::Level` v1

`eng::kLevelApiVersion = 1` congela la superficie para el perfil **ortogonal residente**. No congela las capacidades experimentales de páginas, capas vivas generales ni isométrico.

## Garantías

- El bundle y los bancos externos deben sobrevivir al `Level`.
- Sin heap en `open`, consultas ni presentación.
- Las vistas son no propietarias; las arenas de polígonos/objetos son del llamador.
- Las coordenadas de celda y de mundo no se mezclan: usar `cell_solid_at`/`solid_at_world`.
- `open` valida antes de tocar el display y devuelve un `LevelError` concreto.

## Superficie congelada

- Ciclo de vida: `open`, `close`, `valid`, `error`, `options`, `stats`, `asset`.
- Capas: `base`, `layer`, `layer_count`, `layer_name`, `find_layer`, `tile_at`, `visual_id_at`.
- Cámara: `camera`, wrap X/Y independiente.
- Objetos: `objects`, `logic_objects`, `has_objects`, `build_object_sprites`, `build_object_sprite`.
- Animación: `animation`, `has_animations`, `configure_animator`, `bind_animator`.
- Colisión: `collision`, `material_at`, `solid_at`, `cell_solid_at`, `solid_at_world`, `rect_free`, `sweep_free`, `move_rect`, `bind_collision`, `bind_shapes`, `bind_polygons`.
- Presentación: `configure_layers`, `layer_stack`, `has_occluders`, `live_layer_count`, `present_live_layers`, `after_actors`, `bind_shadow`, `make_shadow_mask`.
- Páginas residentes: `pages`, `pin_page`, `unpin_page`.
- Arenas: `LevelOpenOptions::polygon_storage`, `polygon_vertices`, `object_storage`, `object_image_storage`, `object_animation_storage`, `object_pair_storage`.

## Experimental (no congelado)

- `TilePageSlots`, `PagedLayerView`, `PagedLevelPresenter`, `TilePageFence`.
- `FileTilePageSource` y la demo 213: precargan páginas; la evicción real sigue en T8.
- Capas vivas generales (`Overlay`/`Occluder`/`Parallax` arbitrarios), isométrico y streaming de celdas.

## Fuera de la v1

- `set_layer_visible`, `set_layer_parallax`, `set_layer_mode`.
- `prefetch(camera)`, `set_budget`, `spawn_objects`.
- Cambios de paleta por capa sin Copper/DPF declarado.

Estas firmas no deben usarse en un juego que dependa del contrato estable. Cuando se implementen, entrarán en una versión nueva.

## Consumidor de referencia

208 usa la superficie estable para un juego ortogonal con objetos y colisión. 206/207 cubren mapa base y capas animadas. 213 es experimental de páginas.
