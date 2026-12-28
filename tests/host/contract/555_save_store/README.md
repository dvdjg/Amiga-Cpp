# HOST-555 - save_store

Almacén de guardado D (`eng::SaveStore`): slots con nombre lógico, cabecera `ESV1`, longitud y checksum, más backend host simulado.

## Qué valida

- `make_save_store(backend)` envuelve un backend con `save_read`/`save_write`/`save_erase`; `SaveStore::write/read/erase` hacen round-trip de un payload de hasta 512 bytes.
- `read` devuelve `Missing` para un slot inexistente, `Corrupt` si se altera un byte de la cabecera/checksum, `TooLarge` si el payload no cabe en el destino o en `kMaxBytes`, `Invalid` con nombres fuera de `[A-Za-z0-9_-]` o demasiado largos.
- `App::save()` se construye en el arranque D: un juego host escribe un récord, lo relee y lo borra a través de `HostBackend` sin tocar DOS ni ficheros.
- `run_game` planar en host llama `prestart` antes de `init`, conserva el slot escrito en `prestart` y se detiene al segundo frame cuando el juego llama `app.request_stop()`.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/555_save_store
```

## Referencia

`engine/include/eng/api/game_api_types.hpp` (`SaveStore`, `SaveResult`, `SaveStatus`), `engine/include/eng/api/game.hpp` (`App::save`), `engine/include/eng/api/game_api_runtime.hpp` (`HostBackend::save_*`), `engine/include/eng/platform/amiga/backend.hpp` (`save_*`, `flush_saves`).
