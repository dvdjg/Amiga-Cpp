# HOST-514: colliders poligonales externos

Valida `CollisionPolygonView`, `PolygonGrid` (AABB hash), point-in-polygon y
`Level::bind_polygons`/`rect_free`, incluido un polígono con coordenadas >4096.

```bash
bash tools/run-host-tests.sh tests/host/field/514_polygon_collision
```

Salida esperada: `HOST-514 OK: polígonos, AABB y rect_free.`
