# HOST-510: proyección isométrica y profundidad

Valida `eng::map::IsoProjection` y `IsoDepthKey` con dos escalares (`s32` y `float`): proyección de celda a pantalla, inversa, picking del rombo visible y orden estable por profundidad/sublayer.

## Qué comprueba

1. `project` sitúa el origen y las celdas vecinas con la fórmula `(u-v)*half_width`, `(u+v)*half_height` y descuenta la elevación.
2. `unproject` recupera la celda y `pick_diamond` rechaza un punto fuera del rombo aunque caiga en el bounding box.
3. El test se instancia con `s32` y `float`, así la cabecera no impone un escalar concreto.
4. `IsoDepthKey` ordena por `u+v`, después por subcapa y por desempate estable.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/field/510_iso_projection
```

Salida esperada: `HOST-510 OK: proyección iso, inversa, picking y profundidad.`
