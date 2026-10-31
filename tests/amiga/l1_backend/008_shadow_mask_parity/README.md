# L1-008: sombra 1bpp del Blitter contra `paint_cpu`

Test **on-target** de `eng::map::ShadowMaskLayer` con `LogicBlit` (minterm `$C0`, `D = A & D`) y su referencia portátil `paint_cpu`. La sonda es estática y determinista: bitmap planar/interleaved, máscara keep 1bpp de 192×152 y un fondo de 160×120 con 4 planos.

## Qué valida

| Bit | Caso | Contrato |
|---|---|---|
| 0 | planar, `src_x=0` | `paint` (Blitter) == `paint_cpu` |
| 1 | planar, `src_x=13` | `paint_cpu` == oráculo bit a bit independiente |
| 2 | interleaved, `src_x=0` | `paint` == `paint_cpu` |
| 3 | interleaved, `src_x=13` | `paint_cpu` == oráculo |
| 4 | ambos layouts, `src_x=13` | `paint` rechaza el recorte no alineado |

La ruta Blitter solo cubre `src_x` múltiplo de 16: el barrel shifter desplaza a la derecha y no puede extraer una ventana interior con la misma semántica que el recorte por CPU. La ruta oficial para sombras con desplazamiento arbitrario es `paint_cpu`; `LevelPresenter::bind_shadow` la usa al materializar la máscara.

`verify.sh` exige `detail == 0x1f`.

## Ejecución

```bash
bash tests/amiga/l1_backend/008_shadow_mask_parity/verify.sh
```

Salida esperada:

```text
[L1-008] OK: paint alineado coincide con paint_cpu; paint_cpu con shift coincide con el oráculo; paint rechaza src_x no alineado.
```
