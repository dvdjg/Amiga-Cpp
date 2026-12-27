# HOST-554 - input_audio_api

Ampliación del contrato D de entrada y audio: flancos (`pressed`/`released`/`any_pressed`), teclas comunes `eng::Key`, política de SFX D (`eng::SfxOptions`) y consulta/volumen de música.

## Qué valida

- `Input::begin_frame()` congela el frame anterior y los flancos de pad 0/1, ratón y teclado solo disparan en la transición (mantener un botón no repite `pressed`; soltar dispara `released`).
- `eng::Key` coincide con los códigos comunes del AHRM (Return 0x44, Escape 0x45, cursores 0x4c–0x4f, F1 0x50, F10 0x59), incluye dígitos y letras posicionales (`Digit1=0x01`, `Q=0x10`, `A=0x20`, `Z=0x31`) y `key(Key)`/`key_pressed(Key)` funcionan.
- `Input::keys.held`/`key_held()` exponen la tecla mantenida y `eng::KeyRepeat` produce la pulsación inicial y repeticiones tras `delay_frames`/`period_frames`, reiniciando al cambiar o soltar la tecla.
- `SfxOptions` (prioridad, instancias, cooldown, ducking) compila en `App::define_sfx` sin exponer `eng::audio::SfxSpec` al juego; `play_music`/`stop_music` actualizan `music_playing()`.
- `set_master_volume`/`set_music_volume`/`set_sfx_volume` saturan a 0..64 en el backend de host.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/554_input_audio_api
```

## Referencia

`engine/include/eng/api/game_api_types.hpp` (`Key`, `KeyRepeat`, `PadEdges`, `Input`, `SfxOptions`), `engine/include/eng/api/game.hpp` (`define_sfx`, `music_playing`, volúmenes), `engine/include/eng/platform/amiga/input_poll.hpp` (`KeyboardState::held`), `docs/engine/architecture/GAME_API_V1_SPEC.md` §7–§8.
