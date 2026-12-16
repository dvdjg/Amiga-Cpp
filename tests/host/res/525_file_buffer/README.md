# HOST-525 — `res::FileBuffer` (lectura asíncrona a buffer fijo)

Test host de `engine/include/eng/res/file_buffer.hpp`: `FileBuffer<Capacity>` envuelve `AsyncRead` con un buffer fijo en BSS, estado de la lectura (`begin`/`on_msg`/`reset`), truncado a capacidad, `FileBytes` informado por el sistema de archivos y vista tipada `view<Tag>()`. Usa un backend falso de `eng::os::file_*`; es una pieza reutilizable por cualquier género para cargar bundles, configuraciones o lotes de datos desde disco.

```bash
bash tools/run-host-tests.sh tests/host/res/525_file_buffer
```
