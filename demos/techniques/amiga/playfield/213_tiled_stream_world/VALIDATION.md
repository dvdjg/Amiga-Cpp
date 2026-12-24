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
- **Medida**: `measure-fps` A500_release: **49,53 fps PASS** avanzando la cámara **1 px/frame** (50 px/s; antes 2 px/frame daba 42,39 fps FAIL por el coste del avance de 2 px en el Tiled EHB de 6 planos). `src/VISION.md` regenerado con 4 frames de `sequence/` (Ollama no aprecia artefactos; su descripción de contenido no se usa como prueba). Título/escenas y música por escena **no migrados aún** (§9 sigue parcial). **Intento de audio (revertido):** registrar `testmod.p61` con `INCBIN` + `app.audio_init()` + `app.play_music("theme")` compila y `run-demo` alcanza READY, pero `measure-fps` se queda sin READY (timeout, `state=0`); no se deja en el árbol hasta resolver el presupuesto de memoria/IRQ del mixer en 213.
