# HOST-515: prefetch cooperativo de páginas

Valida `TilePagePrefetcher`: cola acotada de páginas RAM→Chip, copia por slices de palabras, transición `Pending → Ready` en `TilePageCache`, desalojo LRU coherente con `TilePageSlots` (la víctima pasa a `Missing`), recarga de páginas `Ready` sin slot, métricas `requested_pages`/`completed_pages`/`bytes_completed` y validación de rangos.

```bash
bash tools/run-host-tests.sh tests/host/field/515_tile_page_prefetch
```

Salida esperada: `HOST-515 OK: prefetch RAM -> Chip por slices.`
