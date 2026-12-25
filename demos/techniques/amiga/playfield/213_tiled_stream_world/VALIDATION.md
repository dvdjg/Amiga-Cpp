# Validación 213

- `A500_release`: READY, sin fallo de memoria ni de escena.
- Config: 104 KB de Chip para el engine, 16 KB Fast, 8 KB Slow; 5 slots/páginas en Chip (307.200 B).
- El banco fuente se sirve desde `dh1:pages.bin`; no está incrustado en Chip.
- Secuencia de 16 frames: scroll horizontal sin ruido, huecos ni placeholders. Se precargan las 5 páginas antes de arrancar; no hay eviction en esta versión.
- Secuencia de 16 frames revisada localmente: sin ruido, huecos ni placeholders.
- Pendiente: eviction real con 4 slots, medición de fps y validación con visión.
- La salida de Ollama no se considera prueba concluyente: describió la escena como isométrica.

## Migración a la fachada `App` (2026-12-23)

- **Fachada**: 213 ya no instancia `AmigaBackend`/`Engine` ni llama `presenter.begin/frame`: usa `eng::amiga::run_demo`, `prestart(auto& app)` para abrir el bundle, crear el presenter con `app.own<Presenter>()` (respaldo estático BSS, **sin add-on Slow**) y precargar las 5 páginas con AmigaDOS vivo, e `init(app)` con `app.add_level(*presenter)`. El `App` conduce el presenter por frame; la memoria explícita es `104 KB` Chip + `0 KB` Slow + `8 KB` frame y el modo `VblankWait::Active`.
- **Verificación**: `bash demos/techniques/amiga/playfield/213_tiled_stream_world/prepare.sh`, build release, `run-demo --config A500_release` READY y captura OK (`detail=0x21300000`).
- **Medida con música**: `measure-fps` A500_release: **49,13 fps PASS** (`145 997` ciclos/frame, ventanas 46,8/49,5/49,1/49,1/47,9/49,2/47,9/49,2, `detail=0x21300001` con audio vivo comprobado a frame 150: `music_playing`, `p61.is_playing` y posición avanzada). El tema `theme.p61` se copia a `dh1:` y se carga en `g_file_staging` tras precargar las páginas (no se incrusta: +5 KB en el hunk MEMF_CHIP hacía fallar la carga de AmigaDOS con error 103). El audio usa **`AudioMode::MusicOnly`**: 4 canales para P61 y **sin** SfxMixer/IRQ de mixer (el mixer SW idle costaba ~5 fps: 49,1→44,4). `VblankWait::Active` es imprescindible aquí (`Polling` cuesta otros ~5 fps). Secuencia de 4 frames capturada; `src/VISION.md` regenerado: describe la escena correctamente en frames posteriores pero señala un **glitch en la esquina superior izquierda del frame 0** de la secuencia (pendiente de aislar: captura/refill de bloque al arranque, no reproducido en captura estática). Título/escenas siguen pendientes (§9 parcial).
- **Intento de escena de título (revertido, bloqueo real):** añadir `TitleScene` con `App::screen()` (`push_scene`/`set_scene`) compila, pero `App::screen()` arrastra el rasterizador/fuente y el ejecutable pasa de **559 404 a 572 060 bytes**; AmigaDOS vuelve a fallar la carga con **error 103** (`Unable to load :a.exe`). No se puede meter una escena de título por `Screen` sin liberar ~12 KB del binario o usar una vía que no enlace `Screen` (título Copper/presenter); queda documentado como siguiente trabajo.
- **Causa raíz del fallo de audio anterior**: el `INCBIN` del módulo engordaba el ejecutable por encima del límite de carga de AmigaDOS (error 103 antes de `run_demo`, por eso `state=0`); cargarlo desde `dh1:` y usar el modo sin mixer lo resuelve sin tocar el presupuesto de 50 Hz.
