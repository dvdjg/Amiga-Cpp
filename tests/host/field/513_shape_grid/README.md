# HOST-513: broadphase `ShapeGrid`

Valida la rejilla hash de 16×16 bloques de 128 px con 128 shapes, incluidos centros lejanos (>4096 px) y el fallback de capacidad.

```bash
bash tools/run-host-tests.sh tests/host/field/513_shape_grid
```

Salida esperada: `HOST-513 OK: ShapeGrid con 128 shapes y hash > 4096 px.`
