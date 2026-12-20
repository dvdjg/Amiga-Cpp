# Tests HOST — res

Categoría `res` de la batería host (L1). El índice de categorías está en [../README.md](../README.md) y la taxonomía en [docs/testing/TAXONOMY.md](../../../docs/testing/TAXONOMY.md).

## Catálogo

| ID | Test | Qué cubre |
|----|------|-----------|
| HOST-012 | [assets_uaf](012_assets_uaf/README.md) | `eng/assets/uaf.hpp`: contenedor UAF-R (`Blob`/`Reader`/vistas) — bind/find/data + errores. |
| HOST-248 | [dynloader](248_dynloader/README.md) | Recursos: `DynLoader` (`eng/res/dynloader.hpp`) — `.englib` relocatable (relocaciones + símbolos). |
| HOST-254 | [asset_cache](254_asset_cache/README.md) | Recursos: `AssetCache` (`eng/res/asset_cache.hpp`) — ciclo, presupuesto, desalojo por prioridad/LRU y `pin`/`refcount`. |
| HOST-255 | [io_route](255_io_route/README.md) | Recursos: `IoUser` (cookie) y `route_io` (`eng/res/resources.hpp`) — enrutado de `FileDone`/`FileError` por `tag` sin cruzar consumidores. |
| HOST-258 | [hunk_loader](258_hunk_loader/README.md) | Recursos: cargador **HUNK** (`eng/res/hunk.hpp`) — segmentos en `LinearArena`, relocaciones (32/32SHORT) y símbolos; detección de formato `.englib`/HUNK en `DynLoader`. |
| HOST-325 | [budget](325_budget/README.md) | Recursos: `Budget` (`eng/res/budget.hpp`) — presupuesto de memoria (used/remaining/capacity, `can_fit` Chip/Slow/Fast) sobre las arenas del `MemorySystem`. |
| HOST-326 | [load](326_load/README.md) | Recursos: `res::load<Tag>` (`eng/res/load.hpp`) — carga tipada a `Block<Tag>` con medio/alineación por dominio (`DomainAsset`), copia y rechazo por overflow. |
| HOST-328 | [load_file](328_load_file/README.md) | Recursos: `res::load_file<Tag>` (fichero, `os::file_*`) — abrir/medir/reservar/leer/cerrar con backend falso en memoria; caminos de error (no existe, lectura corta, overflow). |
| HOST-331 | [asset_runtime](331_asset_runtime/README.md) | `AssetRuntime` (`AssetCache` + `route_io`) — `load`, `on_msg(FileDone)`/cierre del handle, `get`, backend con hook `finish` y compatibilidad con backends sin él. |
| HOST-332 | [asset_typed](332_asset_typed/README.md) | Recursos: `AssetRuntime::bytes<Tag>`/`chip_view<Tag>` + `graphics::planar_bitmap_view`, `decode_sprite_view` y `playfield::decode_tilemap_view`: vistas de dominio y decodificación de frontera desde Chip con validación de geometría. |
| HOST-340 | [block_pool](340_block_pool/README.md) | Recursos: `BlockPool` (`eng/memory/block_pool.hpp`) — pool *first-fit* **con `free` real** (no LIFO) + fusión, **base alineada una vez** (evita el «peyote»), tabla de huecos configurable (`slots_left`) y genérico por medio (`MemoryKind`). |
| HOST-348 | [memory_manager](348_memory_manager/README.md) | Recursos: `MemoryManager` (`eng/memory/memory_manager.hpp`) — bundle de **bancos tipados** Chip/Slow/Fast (`MemBank`), acceso por banco sin `MemoryKind` en runtime. |
| HOST-349 | [mem_bank](349_mem_bank/README.md) | Recursos: `MemBank<Bank>` (`eng/memory/mem_bank.hpp`) — reserva **tipada por banco** (`Block<Tag,Bank>`/`Address<Bank>`); el medio va en el tipo (compile-fail si DMA recibe Fast). |
| HOST-351 | [mem_address](351_mem_address/README.md) | Recursos: `Address<K>` (`eng/core/types/memory_kind.hpp`) — **banco en el tipo** (Chip ≠ Fast) + **aritmética de dirección** (`addr+off→addr`, `addr−addr→offset`) sin perder el tipo.
| HOST-353 | [asset_table](353_asset_table/README.md) | Recursos: `AssetTable` (`eng/res/asset_table.hpp`) — tabla declarativa de assets **en memoria** por nombre + dominio (`get<PlaneTag>(...)→ByteView`), sin tamaños ni punteros en la lógica. |
| HOST-364 | [allocator_sharing](364_allocator_sharing/README.md) | Recursos: un **único asignador por medio** — `BlockPool::configure_backing`/`MemoryManager::configure_backing` enlazan los bancos a las arenas («mismo cursor»): reservas de arena y banco **sin solape**. |
| HOST-383 | [scratch_arena](383_scratch_arena/README.md) | Recursos: `ScratchArena` (`eng/memory/arena.hpp`) — arena de **scratch LIFO** (`mark`/`release`) + `MemorySystem::reset_frame`: la otra vida útil frente al `BlockPool` persistente. |
| HOST-384 | [telemetry](384_telemetry/README.md) | Recursos: `telemetry_from` (`eng/debug/telemetry.hpp`) — panel de memoria desde los **bancos** (`MemoryManager`) + scratch de frame + fragmentación del pool. |
| HOST-386 | [assets_result](386_assets_result/README.md) | `eng::Assets` con **`Result`** (`add_checked`/`create_checked`): causa del fallo (InvalidArgument/OutOfMemory/HardwareLimit) y `reset_phase`/`clear` que liberan en orden inverso. |
| HOST-398 | [res_decode](398_res_decode/README.md) | Recursos: `eng::res::decode` (`eng/res/decode.hpp`) — etapa **genérica** de decodificación (`Raw`/`Zx0`) compartida por loader y audio; el descompresor ZX0 vive en `eng/res/zx0.hpp`. R6.5. |
| HOST-400 | [engz](400_engz/README.md) | Recursos: contenedor **`.engz`** (`eng/res/engz.hpp`) — cabecera (codec/tamaños/alineación) + **CRC-32** + `build`/`parse`/`decode`/`verify`. R6.4. |
| HOST-401 | [hunk_banks](401_hunk_banks/README.md) | Recursos: `HunkImage::load(image, MemoryManager&, policy)` — **banco por segmento** (`HUNKF_CHIP`/`FAST`/`Any` → Chip/Fast/Slow con fallback), `owns_memory` y `unload`. R6.3. |
| HOST-402 | [dynloader_owner](402_dynloader_owner/README.md) | Recursos: `DynLoader` **propietario** (`load(..., MemoryManager&)` + `unload(h, mem)`) — `.englib` copiado a bloque / HUNK por banco, error sin fugas. R6.6. |
| HOST-410 | [zone_load](410_zone_load/README.md) | Recursos: cadena de zona (`Vfs.read_all` → `.engz` → `HunkImage`) — carga de overlay end-to-end en host (R6.7, versión host). |
| HOST-525 | [file_buffer](525_file_buffer/README.md) | Recursos: `FileBuffer<Capacity>` (`eng/res/file_buffer.hpp`) envuelve `AsyncRead` con buffer fijo, `begin`/`on_msg`/`reset`, truncado a capacidad, `file_bytes`/`requested`/`received` y `view<Tag>()`. |
| HOST-526 | [tilemap_file](526_tilemap_file/README.md) | Recursos: `TilemapFile<BankCapacity, CellsCapacity>` (`eng/api/tilemap_file.hpp`) - dos `FileBuffer` (banco + celdas), `on_msg`, validación de geometría/stride y `TilemapView` cuando ambos están listos. |
| HOST-527 | [palette_file](527_palette_file/README.md) | Recursos: `PaletteFile<MaxColors>` (`eng/res/palette_file.hpp`) - paleta asíncrona big-endian a `PaletteWords`, rechazo de tamaño impar/ausente/mayor que la capacidad y `reset`. |
| HOST-528 | [level_file](528_level_file/README.md) | Mundo: `LevelFile<Capacity>` (`eng/api/level_file.hpp`) - `FileBuffer` + `Level::open` asíncrono, opciones de apertura, `level()`/`bytes()`, `reset` y rechazo de bundle inválido. |
