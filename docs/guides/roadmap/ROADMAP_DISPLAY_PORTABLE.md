# Roadmap de display portable: efectos, capas y frontends de escena

Plan para cerrar la costura entre el contrato de juego D (`game_api.hpp`/`run_game`) y los motores de display que ya existen en el engine (escena planar, `BitmapStage`, `TilemapWorld`/`DpfWorld`, `XlimitedScene`), de forma que un juego pida efectos y capas portables y cada máquina los resuelva con su técnica (Amiga, Atari ST, Mega Drive, Neo Geo). Es el plan de referencia para agentes que trabajen en paralelo en este frente.

## 1. Evaluación: ¿merece la pena y es tan grave como parecía?

**Sí merece la pena, pero no requiere reescribir `App`.** La afirmación anterior de que «hace falta un `DisplayFrontend` polimórfico en `App`» era una solución más pesada de lo necesario. El engine ya está razonablemente desacoplado en anillos (`PORTABLE_INTENTS.md`, `PLATFORM_LAYERS.md`): el dominio habla de intenciones portables, los motores de scroll/DPF (Amiga) viven detrás de `BitmapStage`/`TilemapWorld`/`DpfWorld`/`XlimitedScene`, y `App` ya sabe convivir con escena planar, capas de scroll (`add_scroll_layer`), mundos propios (`own_world`) y pases de sprites. La demo 227 usa `App + BitmapStage`; 500_caverna usa `App + TilemapWorld`; 202/212 usan `XlimitedScene`. El engine base no está mal diseñado.

Lo que falta es una **costura D concreta**: `run_game`/`GameApiHost` siempre compone una sola escena planar y asume `Screen`/`present()` planares; el contrato D no tiene un objeto de escena de scroll (`StageGame`/`run_stage_game`) ni un adaptador que traduzca una intención `BackgroundLayer` a los motores existentes. Tampoco hay una demo que mezcle contrato D con escenario de scroll/DPF, por eso el hueco no se había visto.

**Por qué no se detectó antes:**
- El crecimiento fue por demos: el camino planar (`App::start()` + `Scene`) y los caminos de scroll/DPF (`BitmapStage`, `XlimitedScene`, `DpfWorld`) se desarrollaron en paralelo y cada uno tiene sus demos y tests, pero nunca se probó su combinación a través de `GameApiHost`.
- 700 es un juego single-screen de un único bitmap de 5 planos; 500_caverna usa `TilemapWorld` directamente desde `App` (no desde `GameApiHost`), y 227 usa `BitmapStage` con `run_demo`, no con `run_game`. Cada consumidor estaba en una sola rama y no ejercitaba la frontera.
- Los tests host cubren `App` con `bind_scene`, `App + BitmapStage`, `World` y el selector de efectos por separado; faltaba un test de integración del host D con un escenario de scroll.

**Conclusión:** no es un fallo estructural del engine; es una **costura incompleta en la fachada D** y falta de validación de integración. La mejor solución es incremental y reutiliza los motores existentes; no un `DisplayFrontend` virtual que sustituya a `App`.

## 2. Arquitectura objetivo (sin sobreingeniería)

```text
  Juego D (escenas, lógica, Screen o StageSurface)
        │  declara: BackgroundLayer/BackgroundGradient/FrameEffects/...
        ▼
  Contrato D (game_api.hpp)
        │  run_game(game, display)        -> juego planar (700, actual)
        │  run_stage_game(game, display)  -> juego con escenario de scroll/DPF (nuevo)
        ▼
  Core de resolución portable (BackgroundPlan, EffectCaps, degradación)
        │  elige estrategia y host
        ├── PlanarGameHost (actual GameApiHost) ── App::start() + escena planar + Screen
        ├── ScrollStageHost (nuevo) ───────────── App + BitmapStage / TilemapWorld / DpfWorld
        │        └── BackgroundPlan::SplitPlayfield / HardwareFineScroll / CpuBlit
        └── Backends por máquina (Amiga ahora; ST/MD/Neo Geo después)
```

Reglas de diseño:

- **Dispatch estático, no virtual:** `run_game` y `run_stage_game` eligen host en compilación (`if constexpr`/plantillas); no se añade vtable ni estado imposible a `App`. Los juegos existentes no cambian.
- **No mezclar `Screen` planar con un stage DPF en la misma escena:** un juego con `SplitPlayfield` usa el host de escenario y dibuja sobre su superficie/actores; un juego planar (700) sigue en `PlanarGameHost`. Si en el futuro se quiere primer plano D sobre DPF, se hace con una capa D de actores/tiles sobre el mundo (`World`/`SpriteLayer`), no forzando `Screen` sobre un bitmap ajeno.
- **Los motores existentes se envuelven, no se reescriben:** `ScrollStageHost` posee/conduce `BitmapStage` (Single) o `TilemapWorld`/`DpfWorld` (DPF/parallax) y expone al juego D solo `StageSurface`/`BackgroundLayer`/`SpriteLayer`/`Input`/audio/assets. El takeover, doble buffer y Copper siguen siendo del motor de escenario.
- **La intención portable manda:** `BackgroundPlan` (`None`/`CpuBlit`/`HardwareFineScroll`/`SplitPlayfield`) sale de `BackgroundLayer + EffectCaps + planos libres`. El host de escenario ofrece `SplitPlayfield`/`HardwareFineScroll`; el host planar ofrece `CpuBlit` por `Screen::bitmap` (ya implementado). Cada backend declara `EffectCaps`.
- **Degradación explícita:** si el host/backend no puede una estrategia, se baja a la siguiente (`SplitPlayfield` → `HardwareFineScroll` si es 1:1 → `CpuBlit` → `None`) y se reporta `approximated`; nunca se rompe el juego.
- **Instrumentación como ciudadano de primera:** un runner de trazas sobre WinUAE+MCP (registros por frame, CRC, watchpoints con origen) valida cada fase sin depender de capturas estáticas.

## 3. Fases y entregables

### F0 — Auditoría y contrato de hosts (1–2 días, 1 agente)
- Documentar las costuras reales de `App` (escena planar, `add_scroll_layer`, `own_world`, `own`, `add_sprite_pass`, `set_fine_scroll`) y qué ofrece cada motor (`BitmapStage`, `TilemapWorld`, `DpfWorld`, `XlimitedScene`, `FineScroll`).
- Escribir el contrato D mínimo de `StageSurface`/`StageGame` y las reglas de convivencia con `run_game`; decidir si `StageSurface` reutiliza `Screen` (solo operaciones compatibles) o es un tipo nuevo.
- Gate: documento de arquitectura revisado + tests host de compilación de las firmas (sin implementación).
- Estado: **hecho** — contrato y costuras en `docs/engine/architecture/display-hosts.md`; `StageSurface` en `engine/include/eng/api/game_api_types.hpp` y declaración de `run_stage_game` en `game_api_runtime.hpp`; gate `tests/host/contract/541_stage_contract`.

### F1 — `ScrollStageHost` sobre `BitmapStage` (3–5 días, agente A)
- Nuevo host D (`eng/api/game_stage_runtime.hpp` o similar) con `init/update/render`, pila de escenas, input y audio compartidos con `GameApiHost`.
- Envoltura de `BitmapStage<Backend>`: configuración desde `BackgroundLayer`/`StagePlan`, `set_camera`/`scroll_x`, superficie de dibujo D (o primitivas mínimas), `present` que delega en el pump de scroll de `App`.
- Reutilizar `App::add_scroll_layer`, `pump_scroll_layers` y `BitmapStage::begin` tal como hace 227; no duplicar Copper/buffers.
- Gate: demo host/mock con 1 capa bitmap + scroll; `run_stage_game` compila en host; no cambia `run_game` ni 700.
- Estado: **hecho en Single/BitmapStage** — `engine/include/eng/api/game_stage_runtime.hpp` (`StageApp`/`ScrollStageHost`, `run_stage_game` con `HostBackend` o `run_demo` Amiga + `BitmapStage`/`FlatScrollLayer`), `HOST-542` (vocabulario de `StageApp`, `CpuBlit` simulado, orden por `depth`, scroll) y sonda Amiga `out/tmp/stage_smoke` (build + READY). DPF/Xlimited/FineScroll quedan para F3.

### F2 — Fallback CPU y referencia portable (2–3 días, agente B, paralelo a F1)
- Implementar `CpuBlit` real como referencia en host/backend sin scroll HW: ventana visible por copia de filas/columnas usando `Screen`/`Playfield` CPU o `Screen::bitmap` cuando haya backend gráfico; contrato de degradación (`EffectSupport`/`BackgroundPlan`).
- Tests host con `MockBackend`/`FramePlan` (ampliar HOST-234): 2 capas, orden, `source_x/shift`, contención en pantalla, capas inválidas, `None`.
- Gate: `CpuBlit` produce píxeles correctos en mock y `resolve_background_layer` elige bien para Amiga/ST/sin-paleta.

### F3 — DPF/Xlimited y `HardwareFineScroll` (4–6 días, agente A tras F1; parte de F3 puede ir en paralelo con F4)
- `ScrollStageHost` con `TilemapWorld`/`DpfWorld`/`XlimitedScene` para `SplitPlayfield` (2 playfields con scroll/parallax) y `FineScroll`/`BPLCON1` para `HardwareFineScroll` 1:1.
- Adaptar 202/227/212 como referencia de uso (sin romper sus demos); documentar límites de split/ring/Copper y el presupuesto de bus.
- Gate: demo de parallax (F4) ejecutándose por el host D; host tests de selección de estrategia con mocks.
- Estado: **parcial** — el host F1 cubre Single (`BitmapStage`); el DPF se conduce con el hook `stage_begin_dpf` que aporta el juego (`TilemapWorld` en la demo 228). `FineScroll`/`XlimitedScene` directo y la internalización de la config DPF en el host siguen pendientes.

### F4 — Demo mínima de parallax + assets propios (2–3 días, agente C, puede empezar con el contrato de F1)
- Nueva demo de 2 capas (fondo lento + capa rápida/opaca o transparente) + degradado de fondo (`BackgroundGradient`), con assets propios (pipeline documentado en `prebuild.sh`, sin reutilizar assets de 700).
- Validación con WinUAE+MCP: traza por frame de `BPLCON0/1/2`, `BPLxPT`, `BPL1MOD/BPL2MOD`, `DMACON`, `VPOSR/VHPOSR`; CRC/framebuffer por frame; `analyze-fps` (20/60 s), `scene-regions`/VLM. Sin tocar 700.
- Gate: 49 fps PASS estable, sin tearing/artefactos, vision OK, informe en `VALIDATION.md` con registros/CRC.
- Estado: **hecho (con hook DPF del juego)** — demo `demos/techniques/amiga/playfield/228_parallax_stage`: DPF 3+3 con PF1 rápido (islas/cristales/aves/columnas) y PF2 a mitad de velocidad (`dpf.parallax_x`), assets propios generados por `assets/gen-art.mjs` en `src/prebuild.sh`, ejecutándose por `run_stage_game`; `measure-fps` 20 s mediana **49,92 fps PASS** (1,001 campos/frame), `analyze-sequence.sh` + VLM (`src/VISION.md`), `hw-trace` con `BPLCON0=0x6600`, `BPLCON1`/punteros por frame y CRC variable; `VALIDATION.md` en la demo. Queda pendiente internalizar la config DPF en el host (hoy el juego aporta `TilemapWorld` por `stage_begin_dpf`).

### F5 — Trazabilidad WinUAE+MCP (2–3 días, agente D, paralelo a F1–F4)
- Runner/herramienta `tools/debug/hw-trace.mjs` (o extensión del MCP) que arranque con el runner, capture por frame registros custom/CRC/framebuffer, permita deshabilitar bitplanes/sprites/Copper por `DMACON`/`BPLCON0`/`BPLCON2` y watchpoints con origen (`cpu`/`copper`/`blitter`/`dma`).
- Salida NDJSON/JSON + comparador entre commits; documentar en `docs/tools/` y `docs/debugging/`.
- Gate: traza reproducible de una demo existente (p. ej. 202/227) con CRC estable y detección de un cambio de registro provocado.
- Estado: **hecho** — `tools/debug/hw-trace.mjs`, `docs/tools/hw-trace.md` y `docs/debugging/hw-trace.md` (evidencia en 227 y 700: CRC/registros por frame vía `mem` vivo, `render bpl off` reflejado en `DMACON` `0x3c3→0x2c3→0x3c3`, poke `BPL6PTH` `0x1234` detectado y restaurado exacto, watchpoint `INTREQ` con `src=cpu`). Además se corrigió el fork WinUAE-DBG (`../WinUAE-DBG/od-win32/barto_gdbserver.cpp:875-926,1673-1692`, binario recompilado): lecturas custom refrescadas por `m`/`mem` y escritura por `wput` de palabras.

### F6 — Secuencias dirigidas de 700 (2–3 días, agente E, independiente de F1–F5)
- Input dirigido (ratón/joy/automatización del runner) para capturar: power-up (ancho), game over y transición de nivel; secuencias separadas.
- Añadir reglas `scene-regions.json` para cada estado si aplica; pasar `scene-regions` + VLM y registrar en `VALIDATION.md`.
- Gate: 3 secuencias verificadas con evidencia de frames/visión.
- Estado: **parcial** — game over dirigido y reproducible (`fire` mantenido tras 30 s: frames 29..32 en game over; `vision-regions-over.json` PASS 3 reglas/4 frames; VLM canónico en `out/tmp/vision700_over/src/VISION.md`; registrado en `VALIDATION.md`). Power-up con pala ancha y transición de nivel: SIN VERIFICAR (el modo auto no recoge la cápsula; la transición no se alcanzó).

### F7 — Validación auditiva de SFX (0,5–1 día, agente E o humano)
- Reproducir `out/tmp/sfx_wav/*.wav` o capturar audio del emulador (si se instrumenta); confirmar timbre/volumen y documentar en `VALIDATION.md`. Hasta entonces queda **SIN VERIFICAR**.
- Estado: **parcial** — análisis objetivo de los 4 WAV (11 015 Hz, 8 bit, mono; duración, pico/RMS dBFS y pico espectral) registrado en `VALIDATION.md`; audición subjetiva humana pendiente.

### F8 — Otros backends (paralelizable por máquina tras F2/F0)
- Atari ST (Shifter + paleta/raster CPU, sin blitter base), Mega Drive (VDP planos/sprites/CRAM), Neo Geo (fix layer/sprites/paletas por línea, sin framebuffer): cada uno implementa `EffectCaps`, el resolver CPU/scanline y un `ScrollStageHost`/backend propio; no cambian el juego D.
- Gate por backend: mock host + demo mínima con la misma intención `BackgroundLayer`/`BackgroundGradient`.
- Estado: **parcial (perfiles + selección)** — `eng/platform/atari_st|megadrive|neogeo/effect_caps.hpp` con `EffectCaps` y `resolve()` sobre el resolvedor común; `HOST-543` valida selección/degradación (ST fine+CPU, MD/Neo Geo sin framebuffer → `None`). Backends reales y demos mínimas por máquina pendientes.

### F9 — Migración opcional de 700 / DPF (solo si F4/F3 están cerrados)
- 700 puede quedarse planar (su presupuesto es muy justo y su arte es de 5 planos); si se migra, hacerlo después con recocido de arte y revalidación completa. No es requisito para cerrar el diseño portable.

## 4. Paralelización con agentes

| Workstream | Puede empezar | Depende de | Archivos que posee (evitar solapes) |
|---|---|---|---|
| A. `ScrollStageHost` BitmapStage + DPF/Xlimited | F0 | F0 | `engine/include/eng/api/game_stage_runtime.hpp`, `engine/include/eng/api/game.hpp` (solo puntos de enganche), `engine/include/eng/scene/*` mínimos |
| B. `CpuBlit` + tests host/mocks | F0 | F0 | `engine/include/eng/graphics/palette.hpp`/`game_api_types.hpp` (BackgroundLayer/plan), `tests/host/ui/234_app_screen` |
| C. Demo parallax + assets | F1 (contrato) | F1 interfaz, F3 para DPF | `demos/techniques/amiga/playfield/23x_*/` nuevo, `assets/` nuevos, `VALIDATION.md` de la demo |
| D. Trazador WinUAE+MCP/CRC | F0 | — | `tools/debug/hw-trace.mjs`, `docs/tools/`, `docs/debugging/` |
| E. Secuencias 700 + VLM + audio | F0 | — | `games/700_arkanoid/VALIDATION.md`, `src/VISION.md`, `vision-regions.json`, scripts de captura |
| F. Backends ST/MD/Neo Geo | F2 | F0/F2 contratos | `engine/src/platform/<familia>/`, docs de plataforma |

Reglas de convivencia: cada agente posee sus archivos; los cambios en `game_api.hpp`/`game_api_types.hpp`/`game.hpp` se integran en F0/F1 con un único dueño; la demo y los tests no bloquean a los demás; los gates de integración (F3/F4) los valida el agente A o el integrador.

## 5. Criterios de cierre del frente

- [ ] Existe `run_stage_game` (o entrada D equivalente) con `ScrollStageHost` y tests host de mock scroll; `run_game`/700 sin cambios de comportamiento.
- [ ] `BackgroundPlan` se ejecuta de verdad: `SplitPlayfield` (BitmapStage/DpfWorld) y `HardwareFineScroll` (FineScroll/BPLCON1) en Amiga; `CpuBlit` en fallback; `None` seguro.
- [ ] Demo de parallax de 2 capas + degradado con assets propios, validada con MCP (registros BPLCON/DMACON/VPOSR, CRC, fps, VLM) y `VALIDATION.md`.
- [ ] Capacidades/fallbacks para Atari ST/Mega Drive/Neo Geo documentados y, si se implementan, con su demo mínima.
- [ ] Secuencias dirigidas de 700 (power-up, game over, transición) con `scene-regions` + VLM.
- [ ] SFX de 700 verificados auditivamente (WAV/escucha o captura de audio).

## 6. Riesgos

- **Coste/tiempo del host de escenario:** no es un wrapper trivial; `BitmapStage`/`DpfWorld` tienen su propio ciclo de vida (takeover, doble buffer, pump de scroll). El primer corte (F1, BitmapStage single) debe ser pequeño y con mock antes de DPF.
- **Mezclar `Screen` planar con stage:** evitar por diseño hasta que exista una capa D de actores/tiles; no convertir `Screen` en una abstracción de píxeles universal.
- **Presupuesto de 50 Hz:** el scroll/DPF consume Copper/Blitter; toda demo debe medir 20/60 s y no dar por bueno un diseño sin `analyze-fps`/VLM/MCP.
- **Deriva de contratos:** mantener `PORTABLE_INTENTS.md` y `GAME_API_V1_SPEC.md` como fuente; cualquier tipo nuevo de D se documenta y se prueba en host antes de backend.
