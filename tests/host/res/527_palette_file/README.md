# HOST-527 - `PaletteFile` (paleta asíncrona desde fichero)

Test host de `engine/include/eng/res/palette_file.hpp`: `eng::res::PaletteFile<MaxColors>` compone un `FileBuffer<MaxColors * 2>` con la decodificación big-endian a palabras Amiga `0x0RGB` y devuelve `PaletteWords` cuando el fichero está completo. Cubre lectura pendiente, mensaje ajeno, decodificación, `reset`, tamaño impar, fichero ausente y fichero mayor que la capacidad sin truncar.

```bash
bash tools/run-host-tests.sh tests/host/res/527_palette_file
```
