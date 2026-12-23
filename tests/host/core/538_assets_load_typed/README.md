# HOST-538: carga tipada de assets de juego (`Assets::load<T>`)

Test host de J1: los cuatro tipos de dominio del manifiesto se registran y se recuperan con `Assets::load<T>`, sin que el juego elija banco ni decodifique bytes.

## Qué comprueba

1. `AudioSample`: `add_sample` exige longitud múltiplo de 4 y rechaza duplicados; `load<AudioSample>` devuelve la vista Chip con el contenido copiado; nombre inexistente → vista vacía.
2. `Sprite`: `add_sprite` guarda geometría + hoja; `load<Sprite>` devuelve un `Sprite` válido con ancho/alto/planos/frames/stride; geometría inválida (ancho 0) se rechaza.
3. `MusicModule`: `add<MusicTag>` + `load<MusicModule>` devuelven los bytes del módulo.
4. `TilemapView`: `add_tilemap` + `load<TilemapView>` devuelven banco/mapa/paleta válidos.

## Salida de referencia

```
HOST-538 assets_load_typed: OK
```

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/core/538_assets_load_typed
```
