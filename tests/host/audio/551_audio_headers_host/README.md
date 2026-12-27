# HOST-551 - audio_headers_host

Portabilidad host de las cabeceras de audio del engine: `eng/api/audio.hpp`, `audio_system.hpp`, `game_audio.hpp`, `sfx_mixer.hpp`, `music_player.hpp` y `asm_codec.hpp` deben compilar en un TU host (64 bits) con las implementaciones Amiga encapsuladas en `#if defined(ENG_AMIGA)`.

## Qué valida

- Compilación en GCC/Clang `-std=c++23` (y MSVC) sin asm m68k, sin `MixerEffect` de 20 bytes y sin símbolos `_MixerXxx`/`_P61Xxx`/`_PtXxx` enlazados.
- En host, `SfxMixer` no se inicializa (`ready() == false`, `play()` devuelve `-1`, sin canales ni contador), y los reproductores P61/Pt/OctaMED devuelven `false` (solo Amiga).
- `AudioSystem`/`GameAudio` se instancian y destruyen sin efectos de hardware; `detect_music_format` y los handles de módulo siguen disponibles.
- El camino Amiga no cambia: los bloques `ENG_AMIGA` conservan las envolturas ASM y los `static_assert` de ABI de `MixerEffect`.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/audio/551_audio_headers_host
g++ -std=c++23 -pedantic-errors -Iengine/include -fsyntax-only tests/host/audio/551_audio_headers_host/src/main.cpp
```

## Referencia

`engine/include/eng/audio/{sfx_mixer,music_player,audio_system,game_audio}.hpp`, `engine/include/eng/api/audio.hpp`.
