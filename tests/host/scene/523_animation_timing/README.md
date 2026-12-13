# HOST-523: timing de animación de actor

## Qué cubre

Valida que `graphics::Animation` + `scene::actor_tick` avanzan por ticks de juego y no por frame de vídeo: con frames de 8 ticks, no cambia en los 7 primeros ticks, cambia en el 8, expone el offset de frame (`actor_frame_word_offset`) y vuelve al inicio con `loop`.

## Ejecución

```bash
bash tools/run-host-tests.sh tests/host/scene/523_animation_timing
```

Salida esperada: `OK: animación de actor determinista por ticks.`
