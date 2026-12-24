# Validación 213

- `A500_release`: READY, sin fallo de memoria ni de escena.
- Config: 104 KB de Chip para el engine, 16 KB Fast, 8 KB Slow; 5 slots/páginas en Chip (307.200 B).
- El banco fuente se sirve desde `dh1:pages.bin`; no está incrustado en Chip.
- Secuencia de 16 frames: scroll horizontal sin ruido, huecos ni placeholders. Se precargan las 5 páginas antes de arrancar; no hay eviction en esta versión.
- Secuencia de 16 frames revisada localmente: sin ruido, huecos ni placeholders.
- Pendiente: eviction real con 4 slots, medición de fps y validación con visión.
- La salida de Ollama no se considera prueba concluyente: describió la escena como isométrica.

## Migración a la fachada `App` (2026-12-23)

- **Fachada**: 213 ya no instancia `AmigaBackend`/`Engine` ni llama `presenter.begin/frame`: usa `eng::amiga::run_demo`, `prestart()` para abrir el bundle, configurar `FileTilePageSource`/`TilePagePrefetcher` y precargar las 5 páginas con AmigaDOS vivo, e `init(app)` con `app.add_level(presenter)`. El `App` conduce el presenter por frame; la memoria explícita es `104 KB` Chip + `16 KB` Slow + `8 KB` frame y el modo `VblankWait::Active`.
- **Verificación**: `bash demos/techniques/amiga/playfield/213_tiled_stream_world/prepare.sh`, build release, `run-demo --config A500_release` READY y captura OK (`detail=0x21300000`).
- **Medida**: `measure-fps` A500_release: **42,39 fps** (167 182 ciclos/frame, 1,178 campos/frame, mediana estable FAIL). Es el coste base del Tiled EHB de 6 planos en esta demo (sin HUD/audio); queda pendiente optimizarlo o acotarlo como caso intrínseco. Título/escenas y música por escena **no migrados aún** (la demo no tiene manifiesto de audio; §9 sigue parcial).
