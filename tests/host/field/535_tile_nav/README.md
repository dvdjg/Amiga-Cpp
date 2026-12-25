# HOST-535 — tile_nav

Adaptador de navegación por tiles (`eng::playfield::TileNavGrid`) sobre `TileCollisionView` (`eng/map/tile_flags.hpp`): valida el grid transitable/muro, `index_of` con límites, A* que rodea un muro (extremos y adyacencia del camino), meta sólida sin ruta, margen de agente 2×2 (`cell_clear` y ruta por el hueco inferior) y campo de flujo (`build_flow`/`flow_next`) hacia una meta transitable o rechazo si está bloqueada.

## Uso

```bash
bash tools/run-host-tests.sh tests/host/field/535_tile_nav
```
