# HOST-536: HUD incremental (`HudTextRow` + limpieza directa de la franja)

Test host del **camino caliente** del HUD (`engine/include/eng/hud/strip.hpp`): `HudStrip::clear` escribe el lienzo directamente (`CanvasPlayfield::clear`, O(bytes)) y `HudTextRow<MaxChars>` envuelve `playfield::DiffText` para repintar **solo** las celdas de 16 px cuyo par de glifos cambia. Es la forma de actualizar marcadores sin `clear()`+`apply()` completos.

## Qué comprueba

1. `clear()` con 4 planos y fondo no cero deja todas las esquinas, el centro y los planos con el color de fondo (borra el contenido previo).
2. `HudTextRow::paint`: primer pintado con glifos; texto idéntico no escribe (centinela intacto); cambiar la segunda celda de 16 px no toca la primera; `x` no alineada a 16 se rechaza (`false`) sin avanzar; `reset()` fuerza repintado completo.

## Salida de referencia

```
HOST-536 hud_delta: OK
```

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/ui/536_hud_delta
```
