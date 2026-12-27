# L1-011: `run_stage_game` con `prestart` y `StageApp::save()`

Test **on-target** del arranque de escenario (`eng::run_stage_game`) en Amiga: comprueba que el host reenvía `prestart(auto& app)` con un `StageApp` que expone `save()` antes del takeover y que la caché del `SaveStore` sigue disponible en `init`.

## Qué valida

- En `prestart(auto& app)` (AmigaDOS vivo, antes del takeover): `app.save().valid()`, escritura de `"stage"`, lectura de vuelta con payload idéntico y `erase` de `"stage_tmp"` con lectura posterior `Missing`.
- En `init(auto& app)`: el mismo slot `"stage"` sigue en la caché del backend y se relee correctamente; se registra una `BackgroundLayer` mínima de 320×256 a 1 plano.
- En `update(auto& app)`: `app.surface()` es válida tras la materialización del host de escenario y se publica el detalle en `g_eng_run_status`.

## Evidencia (`detail`)

Bits 0..6 = `0x7f`: `save().valid()`, escritura, lectura+payload, `erase`, lectura en `init`, capa aceptada y `surface().valid()`.

## Ejecutar

```bash
bash tests/amiga/l1_backend/011_stage_save_prestart/verify.sh
```

Salida esperada:

```text
[L1-011] OK: run_stage_game con prestart+StageApp::save, erase y capa materializada (detail=0x7f).
```

## Referencia

`engine/include/eng/api/game_stage_runtime.hpp` (`StageApp::save`, `ScrollStageHost::prestart`), `engine/include/eng/api/game_api_runtime.hpp` (`run_stage_game`), `tests/host/ui/542_scroll_stage_host` (misma ruta en host) y `tests/amiga/l1_backend/010_save_store` (persistencia real en `dh1`).
