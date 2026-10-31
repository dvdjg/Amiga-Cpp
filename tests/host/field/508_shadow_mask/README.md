# HOST-508: máscara 1bpp de sombra y jobs `LogicBlit`

Valida `eng::map::ShadowMaskView` y `ShadowMaskLayer` sin backend: cobertura de la máscara, un job sustractivo por plano, la ruta `paint_cpu` y la telemetría que `Level::bind_shadow` publica en `LevelStats`.

## Qué comprueba

1. `ShadowMaskView::valid` acepta una máscara keep de 32×16 con stride explícito.
2. `paint` encola un job por plano con minterm `$C0` y `bitplane_count=1` cuando `src_x` está alineado.
3. `paint_cpu` limpia los planos dentro de la sombra.
4. `paint` rechaza una máscara de tamaño distinto y un `src_x` no alineado (la ruta oficial para ese caso es `paint_cpu`).
5. `Level::bind_shadow` actualiza `shadow_route`, `shadow_width`, `shadow_height` y `shadow_bytes` en `LevelStats` para el HUD.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/field/508_shadow_mask
```

Salida esperada: `HOST-508 OK: sombra bitplane y jobs LogicBlit.`
