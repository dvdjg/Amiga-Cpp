# L1-011: `run_stage_game` con `prestart`, `StageApp::save()` y `request_stop()`

Test **on-target** del ciclo completo de guardado de un juego de escenario en Amiga: `prestart(auto& app)` recibe un `StageApp` con `save()` antes del takeover, el juego llama `request_stop()`, el host restaura AmigaDOS y ejecuta `flush_saves()`, y una segunda ejecución lee el fichero persistido.

## Qué valida

- **Fase 1**: en `prestart(auto& app)` (AmigaDOS vivo) el slot `"stage"` no existe (`Missing`), se escribe `v1` y se relee; `"stage_tmp"` se escribe, se borra y queda `Missing`. En `init` se relee `v1` y se registra una `BackgroundLayer` mínima de 320×256 a 1 plano; en `update` se comprueba `app.surface().valid()` y se pide `app.request_stop()`. Al salir del bucle, `run_demo` restaura el SO y `flush_saves()` crea `dh1:save_stage.sav` sin temporal.
- **Fase 2**: un proceso nuevo lee `v1` del fichero en `prestart` antes de arrancar el `App`, escribe `v2` y repite el ciclo; `flush_saves()` sustituye el fichero existente por rename con `v2`.
- `verify.sh` valida en ambas fases cabecera `ESV1`, longitud, CRC FNV-1a, payload y ausencia de temporales/slot borrado.

## Evidencia (`detail`)

Bits 0..6 = `0x7f`: lectura esperada en `prestart` (Missing en fase 1, `v1` en fase 2), escritura+relectura, relectura en `init`, `erase`, capa aceptada, `surface().valid()` y `request_stop()`.

## Ejecutar

```bash
bash tests/amiga/l1_backend/011_stage_save_prestart/verify.sh
```

Salida esperada:

```text
[L1-011] OK: run_stage_game prestart+StageApp::save, request_stop y flush_saves en dh1 (v1 y v2).
```

## Referencia

`engine/include/eng/api/game_stage_runtime.hpp` (`StageApp::save`, `StageApp::request_stop`, `ScrollStageHost::prestart`), `engine/include/eng/engine.hpp` (`request_stop`), `engine/include/eng/api/game_api_runtime.hpp` (`run_stage_game`), `tests/host/ui/542_scroll_stage_host` (misma ruta en host) y `tests/amiga/l1_backend/010_save_store` (persistencia directa de `SaveStore`).
