# HOST-521: conversor planar → X-Limited

## Qué cubre

Compara bit a bit el banco que genera `xlimited_build_blocks_bitmap` a partir de `row_fn` con el que genera `xlimited_build_blocks_bitmap_from_planar` desde el mismo contenido en formato `[tile][row][plane]` (32 tiles × 16 × 3 planos): mismo tamaño de BlocksBitmap, mismos bytes en cada posición y reserva en Chip mediante `MemoryManager`.

## Ejecución

```bash
bash tools/run-host-tests.sh tests/host/field/521_xlimited_planar
```

Salida esperada: `OK: conversor planar equivalente bit a bit.`

## Alcance

No mide rendimiento ni valida el Blitter; fija la equivalencia de layout entre el builder por callbacks y el conversor que alimenta `blocks_prebuilt` desde un tilemap de `Assets`.
