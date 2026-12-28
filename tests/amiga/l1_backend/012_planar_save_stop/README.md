# L1-012: `run_game` planar con `prestart`, `App::save()` y `request_stop()`

Test **on-target** del ciclo completo de guardado del juego planar (`eng::run_game`) en Amiga: `prestart(auto& app)` con `App::save()` antes del takeover, escritura en caché, salida ordenada con `request_stop()`, `flush_saves()` al restaurar AmigaDOS y relectura en una segunda ejecución.

## Qué valida

- **Fase 1**: en `prestart(auto& app)` el slot `"planar"` no existe (`Missing`), se escribe `v1` y se relee; `"planar_tmp"` se escribe, se borra y queda `Missing`. En `init` se relee `v1`; en `update` se comprueba `app.input()` y se pide `app.request_stop()`. Al salir del bucle, `run_demo` restaura el SO y `flush_saves()` crea `dh1:save_planar.sav` sin temporal.
- **Fase 2**: un proceso nuevo lee `v1` del fichero en `prestart`, escribe `v2` y repite el ciclo; `flush_saves()` sustituye el fichero existente por rename con `v2`.
- `verify.sh` valida en ambas fases cabecera `ESV1`, longitud, CRC FNV-1a, payload y ausencia de temporales/slot borrado.

## Evidencia (`detail`)

Bits 0..6 = `0x7f`: lectura esperada en `prestart` (`Missing` en fase 1, `v1` en fase 2), escritura+relectura, relectura en `init`, `erase`, `prestart` reconocido, `update` con `input()` y `request_stop()` con parada del bucle planar.

## Ejecutar

```bash
bash tests/amiga/l1_backend/012_planar_save_stop/verify.sh
```

Salida esperada:

```text
[L1-012] OK: run_game planar prestart+App::save, request_stop y flush_saves en dh1 (v1 y v2).
```

## Referencia

`engine/include/eng/api/game_api_runtime.hpp` (`run_game`, `GameApiHost::prestart`), `engine/include/eng/api/game.hpp` (`request_stop`), `engine/include/eng/engine.hpp`, `tests/amiga/l1_backend/011_stage_save_prestart` (misma ruta en `run_stage_game`), `tests/host/contract/555_save_store` (misma ruta en host planar con `HostBackend`).
