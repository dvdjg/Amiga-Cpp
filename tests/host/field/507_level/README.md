# HOST-507: MapBundle v2/v3 y `eng::Level`

Valida la fachada de contenido: catálogo `VisualId` → tile físico, nombre de capa, cámara, estadísticas, objetos y consulta de colisión. Los bundles de prueba son sintéticos y se construyen en memoria.

## Qué comprueba

1. Cabecera v2 de 56 B, tabla de capas con nombre y catálogo de cuatro visuales.
2. `MapAssetView::layer_name`, `LayerView::visual_id_at` y resolución del catálogo en `tile_at`.
3. `Level::open`/`find_layer`/`base`/`stats`/`camera`, incluido `find_layer` en v3.
4. Wrap X/Y independiente: activar solo Y no envuelve X.
5. `TileCollisionView` con wrap X y `solid_at` independiente del tile visual.
6. `MapObjectsView` ligado al nivel y contabilizado en `LevelStats`; pila `TileLayerStack` y helpers `present_live_layers`/`after_actors` con un presenter simulado.
7. `TilePageSlots`/`PagedLayerView`: LRU con pin, reutilización de slot, desalojo de la víctima también en `TilePageCache`, `last_evicted`/`evictions`/`assignments` y placeholder cuando falta la página.
8. Arena de objetos parcial rechazada con `LevelError::InvalidOptions` y `close()`.
9. Rechazo de un bundle con magic inválido sin leer fuera del span.

## Ejecutar

```bash
CXX="/c/.../mingw64/bin/g++.exe" bash tools/run-host-tests.sh tests/host/field/507_level
```
