# HOST-518: metadatos genéricos de objetos animados

Valida `collect_animated_objects`: grupos fusionados de tamaños 32×32, 48×16 y 16×32, modos opaco/enmascarado, rechazo de grupos sin celda válida y truncado por capacidad.

```bash
bash tools/run-host-tests.sh tests/host/field/518_animated_object_metadata
```

Salida esperada: `HOST-518 OK: objetos animados genéricos y truncado.`
