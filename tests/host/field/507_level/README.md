# HOST-507 — MapBundle v2 y `eng::Level`

Valida la segunda versión del bundle Tiled y la primera fachada de nivel: catálogo `VisualId` → tile físico, nombre de capa, cámara, estadísticas, objetos y consulta de colisión. El bundle v2 de prueba es sintético y está construido en memoria; no depende de assets externos.

## Qué comprueba

1. Cabecera v2 de 56 B, tabla de capas con nombre y catálogo de cuatro visuales.
2. `MapAssetView::layer_name`, `LayerView::visual_id_at` y resolución del catálogo en `tile_at`.
3. `Level::open`/`find_layer`/`base`/`stats`/`camera` sobre el bundle v2.
4. `TileCollisionView` con wrap X y `solid_at` independiente del tile visual.
5. `MapObjectsView` ligado al nivel y contabilizado en `LevelStats`; pila `TileLayerStack` y helpers `present_live_layers`/`after_actors` con un presenter simulado.
6. Rechazo de un bundle con magic inválido sin leer fuera del span.

## Ejecutar

```bash
CXX="/c/.../mingw64/bin/g++.exe" bash tools/run-host-tests.sh tests/host/field/507_level
```
