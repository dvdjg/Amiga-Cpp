# HOST-516: política de chunks de páginas

Valida `TilePageChunkPolicy`: alineación de páginas visibles a chunks, lookahead de chunks y alimentación ordenada de `TilePagePrefetcher`.

```bash
bash tools/run-host-tests.sh tests/host/field/516_tile_page_policy
```

Salida esperada: `HOST-516 OK: política de chunks y lookahead.`
