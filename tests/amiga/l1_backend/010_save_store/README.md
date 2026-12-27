# L1-010: SaveStore real en `dh1`

Test **on-target** del almacén de guardado del contrato D (`app.save()` / `eng::SaveStore`) sobre `AmigaBackend` y AmigaDOS, con dos ejecuciones encadenadas por `verify.sh` sobre el mismo directorio `dh1`.

## Qué valida

- En la primera ejecución el slot no existe (`Missing`), se escribe `v1`, se relee de la caché, se borra otro slot (`erase`), se comprueba que queda `Missing` y `flush_saves()` crea `dh1:save_l1010.sav` y elimina el temporal y el slot borrado.
- En la segunda ejecución, un proceso nuevo lee `v1` **antes de arrancar el `App`** (fase de `prestart`, con AmigaDOS vivo), escribe `v2` y `flush_saves()` sustituye el fichero existente por rename sin dejar temporal.
- `verify.sh` valida además la cabecera `ESV1`, la longitud, el checksum FNV-1a y el payload de ambas fases desde el host.

## Evidencia (`detail`)

- Fase 1: `0x1ff` (preparación/lectura/escritura/borrado `0x7f`, fichero definitivo sin temporal `0x80`, slot borrado ausente `0x100`).
- Fase 2: `0x1f` (lectura de v1/escritura de v2/lectura `0x0f`, fichero definitivo sin temporal `0x10`).

## Ejecutar

```bash
bash tests/amiga/l1_backend/010_save_store/verify.sh
```

Salida esperada:

```text
[L1-010] OK: SaveStore en dh1: fase 1 v1+erase, fase 2 lectura de v1 y reemplazo por v2.
```

## Referencia

`engine/include/eng/api/game_api_types.hpp` (`SaveStore`), `engine/include/eng/platform/amiga/backend.hpp` (`save_*`, `flush_saves`), `tests/host/contract/555_save_store` (misma lógica en host).
