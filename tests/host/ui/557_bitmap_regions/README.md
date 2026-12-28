# HOST-557 - bitmap_regions

Test host de `Screen::bitmap` con `source_y`/subrectangulo y del blit interleaved plano.

## Qué valida

- `Screen::bitmap(source, dst, source_x, source_shift, source_y)` copia una ventana de un `Bitmap` asset con `dst.h <= source.height` y `source_y + dst.h <= source.height`; rechaza `dest.x`/`dest.w`/`source_x` no alineados a 16 o `source_y` fuera de rango.
- Con destino y origen interleaved y `dst.h < source.height`, encola **un solo** `BlitJob` `CopyRect` con `bitplane_count=1`, `height=dst.h*planes` y `modulo = row_bytes - words*2` (blit plano que encadena los planos de cada fila física).
- Los píxeles copiados coinciden con la región `source_y` del origen y el resto del destino queda intacto.
- Con `dst.h == source.height` conserva el camino multi-plano (`bitplane_count=planes`, `height=source.height`).

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/ui/557_bitmap_regions
```
