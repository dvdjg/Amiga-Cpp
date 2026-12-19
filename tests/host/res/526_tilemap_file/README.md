# HOST-526 — `TilemapFile` (tilemap asíncrono desde fichero)

Test host de `engine/include/eng/api/tilemap_file.hpp`: `eng::TilemapFile<BankCapacity, CellsCapacity>` compone dos `res::FileBuffer` (banco y celdas), entrega `on_msg` a ambos, valida geometría/stride y devuelve un `TilemapView` tipado cuando ambos ficheros están listos. Se apoya en un backend falso de `eng::os::file_*`; no usa heap ni bloquea el frame.

```bash
bash tools/run-host-tests.sh tests/host/res/526_tilemap_file
```
