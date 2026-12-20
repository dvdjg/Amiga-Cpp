# HOST-528 - `LevelFile` (MapBundle asíncrono desde fichero)

Test host de `engine/include/eng/api/level_file.hpp`: `eng::LevelFile<Capacity>` compone `FileBuffer<Capacity>` con `Level::open(bytes, options)`, carga un `MapBundle` desde un backend falso de `eng::os::file_*`, lo valida al completarse y expone `level()`/`bytes()`. Cubre lectura pendiente, mensaje ajeno, geometría/celdas/paleta, `reset`, fichero ausente y bundle inválido con `LevelError::InvalidBundle`.

```bash
bash tools/run-host-tests.sh tests/host/res/528_level_file
```
