# Documentación de Amiga-Cpp

Índice maestro del árbol documental del proyecto. Este árbol está organizado por
**tema y rol** (no por origen) para que pueda crecer sin reordenarse: cada
documento nuevo debe ir a la carpeta de su tema. La organización del repositorio
completo (fuentes, demos, assets, tools, out/, etc.) está especificada en
[STRUCTURE.md](STRUCTURE.md) — **léela antes de crear cualquier archivo**.

El proyecto construye un **engine de juegos retro con conectores para distintas
plataformas** (Amiga, Atari ST, Megadrive), empezando por Amiga 500. El
repositorio mantiene dos flujos claramente separados:

- **Engine C++23 (`engine/`, `demos/`, `tools/`)**: flujo activo, con
  build/run/analyze orquestados por bash + Node y validación determinista
  (canal lateral, pixel assertions, secuencias, FrameScope, Vision Review).
- **Proyecto C legado (`legacy/`)**: demo Amiga en C con música ProTracker, con
  su propio `legacy/Makefile` y config de depuración F5 en `legacy/.vscode/`. No
  mezclar con el engine.

## Cómo empezar

1. **Reglas operativas y orden de lectura (obligatorio)**: [AGENTS.md](../AGENTS.md) — único punto de arranque: reglas generales, router de tareas y checklist de cierre.
2. **Organización del repo**: [STRUCTURE.md](STRUCTURE.md).
3. **Navegación IA → documentación**: [ai-dev-environment/DOC-MAP-PRINCIPAL.md](ai-dev-environment/DOC-MAP-PRINCIPAL.md).
4. **Estado y continuidad**: [CONTINUATION_CONTEXT.md](CONTINUATION_CONTEXT.md) (puntero al estado vigente) y [roadmap unificado](guides/roadmap/ROADMAP_UNIFICADO.md); para el cierre del API de juego 2D, [análisis y plan J0–J6](guides/roadmap/analisis-cierre-api-juego.md).
5. **Para operar build/run/analyze**: [build/BUILD_AND_RUN.md](build/BUILD_AND_RUN.md) y la **guía transversal del entorno Amiga** (toolchain, compilar A500/A1200/A4000/CD32, WinUAE, GDB/canal lateral, MCP, capturas, perfil, Ollama): [ai-dev-environment/AMIGA_DEV_GUIDE.md](ai-dev-environment/AMIGA_DEV_GUIDE.md).
6. **Para usar el engine (tutoriales + referencia)**: [engine/manual/README.md](engine/manual/README.md).
7. **Para entender el engine (diseño/decisión)**: [engine/README.md](engine/README.md).
8. **Antes de tocar render** (Blitter, Copper, BOBs, sprites, display, beam-safety): [guides/methodology/RENDER_CHANGE_PROTOCOL.md](guides/methodology/RENDER_CHANGE_PROTOCOL.md).

## Estructura del árbol

| Carpeta | Contenido |
|---------|-----------|
| [STRUCTURE.md](STRUCTURE.md) | **Especificación canónica de organización del repositorio** (dónde va cada cosa). |
| [engine/](engine/README.md) | **[manual/](engine/manual/README.md)** — **manual oficial** (tutoriales guiados, niveles de abstracción, referencia completa por módulo y arquitectura con esquemas ASCII; empieza por su índice) · **architecture/** — diseño del engine C++ actual: estilo, drivers gráficos, memoria, propiedad y ciclo de vida (`engine/architecture/MEMORY_OWNERSHIP.md`), política de hardware/ROM, benchmarks de API, IA de juego (`engine/architecture/GAME_AI_LIBRARY.md`), ecosistema vivo (`engine/architecture/SIM_ECOSYSTEM.md`), perfil psicológico de NPC (`engine/architecture/NPC_PSYCHOLOGY.md`), capa RPG/CRPG (`engine/architecture/RPG_LAYER.md`), capa de aventura gráfica (`engine/architecture/ADVENTURE_LAYER.md`), motores de tablero (`engine/architecture/BOARD_GAME_AI.md`), motores de naipes (`engine/architecture/CARD_GAME_AI.md`), inventario de hardware (`engine/architecture/HARDWARE_INVENTORY.md`), concurrencia abstracta (`engine/architecture/PARALLEL_AND_THREADS.md`), mini-SO de mensajes (`engine/architecture/MINI_OS_MESSAGE_LOOP.md` + `MINI_OS_INPUT.md`/`MINI_OS_TIME.md`/`MINI_OS_IO.md`/`MINI_OS_TASKS.md`), recursos (`engine/architecture/RESOURCE_SYSTEM.md`), métricas de recursos y trazas (`engine/architecture/RESOURCE_METRICS.md`), audio (`engine/architecture/GAME_AUDIO.md` + `AUDIO_STREAMING.md` + `AUDIO_COMPRESSION.md`), librería GUI (`engine/architecture/GUI_LIBRARY.md`), sistema de HUD de juego (`engine/architecture/HUD_SYSTEM.md`), revisión de estructura y decisiones (`engine/architecture/ENGINE_STRUCTURE_REVIEW.md`), **contrato D de juego 2D** (`engine/architecture/GAME_API_V1_SPEC.md`), capas de plataforma y contrato de backend (`engine/architecture/PLATFORM_LAYERS.md`), política de cabeceras (`engine/architecture/HEADER_POLICY.md`), subconjunto header-only para consumidores C++23 (`engine/architecture/HEADER_ONLY_SUBSET.md`), generación procedural de bitmaps (`engine/architecture/PROCEDURAL_BITMAPS.md`), hosts de display portable y contrato de escenario D (`engine/architecture/display-hosts.md`), runtime de mapas Tiled (`engine/architecture/TILED_MAP_RUNTIME.md`) y roadmap (en `engine/architecture/`) + histórico del engine C (`engine/c-engine/`). |
| [demos/](demos/README.md) | Efectos demoscene (`demos/effects/`) y pipeline de tiles/EHB (`demos/tile-pipeline/`, con informes IA en `ai-reports/`). |
| [tools/](tools/README.md) | Documentación de las herramientas de desarrollo (build/run/analyze/debug/profile/verify/pipeline). |
| [reference/](reference/README.md) | Referencia por plataforma: `reference/amiga/` (hardware + técnicas), `reference/ahrm/` (AHRM 3.ª edición), `reference/amc-wrobel/`, `reference/emulators/` (rarezas del emulador, con `fichero:línea`), `reference/scumm/` (VM del motor original para la conversión de aventuras), y áreas futuras `atarist/` y `megadrive/`. |
| [guides/](guides/README.md) | Roadmaps vigentes (`guides/roadmap/`, incluido [AUDIO_CORPUS_FREEPD.md](guides/roadmap/AUDIO_CORPUS_FREEPD.md) para el corpus de ajuste de codecs), guías de optimización (`guides/optimization/`) y metodología/agentes (`guides/methodology/`). Estado vigente en [ROADMAP_UNIFICADO.md](guides/roadmap/ROADMAP_UNIFICADO.md); **API de juego 2D estable (prioridad máxima, contrato v1 + juego de referencia + hilos) en [ROADMAP_API_JUGADOR_V1.md](guides/roadmap/ROADMAP_API_JUGADOR_V1.md)**; HUD de juego (`eng::hud`) en [ROADMAP_HUD.md](guides/roadmap/ROADMAP_HUD.md); capa de aventura gráfica (`eng::adv`) en [ROADMAP_ADVENTURE.md](guides/roadmap/ROADMAP_ADVENTURE.md) con su pipeline de importación de clásicos en [ROADMAP_ADVENTURE_IMPORT.md](guides/roadmap/ROADMAP_ADVENTURE_IMPORT.md); display portable (capas/efectos/escenarios de scroll y DPF, con fases paralelizables) en [ROADMAP_DISPLAY_PORTABLE.md](guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md); capa de juego sobre sprites/BOBs (compuestos, trayectorias, mecanismos) en [ROADMAP_JUEGO_SPRITES_BOBS.md](guides/roadmap/ROADMAP_JUEGO_SPRITES_BOBS.md), el plan de detalle de las fases técnicas en [ROADMAP_SPRITES_COMPLETO.md](guides/roadmap/ROADMAP_SPRITES_COMPLETO.md) y la batería de estrés por profundidad, carga y veredicto visual en [stress-sprites-bobs-roadmap.md](guides/roadmap/stress-sprites-bobs-roadmap.md); presentación de juegos 3D (fotogramas intermedios por paneo de cámara y horizonte Copper en DPF) en [ROADMAP_3D_PRESENTACION.md](guides/roadmap/ROADMAP_3D_PRESENTACION.md), renderer 3D de bajo nivel en [ROADMAP_3D_BLITTER.md](guides/roadmap/ROADMAP_3D_BLITTER.md) y API de juego 3D (assets, escena retenida, materiales, animación, visibilidad, colisiones y física) en [ROADMAP_3D_GAME_API.md](guides/roadmap/ROADMAP_3D_GAME_API.md); bitácora histórica del scroll por tiles en [BITACORA_SCROLL_TILES.md](guides/roadmap/BITACORA_SCROLL_TILES.md); plan de organización del engine/tests en [PLAN_ORGANIZACION_ENGINE.md](guides/roadmap/PLAN_ORGANIZACION_ENGINE.md) y de las demos en [PLAN_ORGANIZACION_DEMOS.md](guides/roadmap/PLAN_ORGANIZACION_DEMOS.md); compilación y cabeceras en [ROADMAP_COMPILATION.md](guides/roadmap/ROADMAP_COMPILATION.md). |
| [build/](build/README.md) | Toolchain, build CLI, artefactos y formatos de disco. |
| [emulation/](emulation/README.md) | WinUAE, extensión amiga-debug, MCP, canal lateral, perfiles y automatización del emulador. |
| [debugging/](debugging/README.md) | Depuración: `system/` (sistema WinUAE-DBG: arquitectura, arreglos, entorno) e `investigaciones/` (bloqueos abiertos, post-mortems, consultas). |
| [audits/](audits/README.md) | Auditorías de solo lectura sobre el estado del engine y sus consumidores: fugas del API actual frente al nivel D v1, mapeo de símbolos y bloqueos de plataforma ([API_V1_LEAK_AUDIT.md](audits/API_V1_LEAK_AUDIT.md)). |
| [testing/](testing/README.md) | Validación: pixel assertions, secuencias de frames, FrameScope y Vision Review; taxonomía de tests por plataforma/nivel/categoría ([TAXONOMY.md](testing/TAXONOMY.md)). |
| [ai-dev-environment/](ai-dev-environment/README.md) | Mapa del entorno IA: MCP/WinUAE, canal lateral, evidencias, Ollama local y **doc-map principal de navegación IA → documentación** ([DOC-MAP-PRINCIPAL.md](ai-dev-environment/DOC-MAP-PRINCIPAL.md)). |
| [legacy/](legacy/README.md) | Notas históricas de troubleshooting con ortografía irregular, en cuarentena. |

## Procedencia del contenido

Parte de esta documentación procede del repo hermano **`Cursor-Amiga-C`** (engine
en C con batería de pruebas y sistema de depuración WinUAE-DBG). Ese material se
incorporó **por tema**:

- Conocimiento reutilizable (hardware, técnicas, depuración, WinUAE/MCP,
  metodología) se fusionó con los documentos de este repo en las carpetas
  correspondientes.
- Los documentos de **arquitectura del engine C** (diseño, roadmaps, migraciones,
  batería de pruebas C) quedaron en [engine/c-engine/](engine/c-engine/README.md)
  como historial y prior art.
- Las notas de troubleshooting antiguas con ortografía irregular quedaron en
  [legacy/](legacy/README.md).

> Los enlaces internos de los documentos importados pueden apuntar a la estructura
> del repo original (p. ej. `app/`, `tests/amiga-battery/`, `scripts/`). Trátalos
> como referencia histórica; la fuente de verdad operativa es este repositorio.

## Créditos y atribución

Código e ideas tomadas de terceros, con su licencia. Si incorporas código de una fuente nueva, añádela aquí en la misma pasada.

**Licencia del repositorio:** el runtime y el código propio se distribuyen bajo **GPL-3.0-or-later**, heredada del ecosistema `vscode-amiga-debug` (ese paquete declara `GPL-3.0-or-later` y `support/gcc8_a_support.s` es idéntico a su plantilla); el texto está en `LICENSE` en la raíz. Los componentes de terceros enumerados abajo (p. ej. zlib de aPLib/ZX0, dominio público de ptplayer, assets) conservan su licencia y procedencia propias; revisa cada entrada antes de redistribuir.

### Audio

- **Jeroen Knoester (Photon)** — *Audio Mixer 3.7* (motor SFX por software,
  `support/audio_mixer/`; powerprograms.nl). Integrado de forma nativa. Ver
  `engine/architecture/AUDIO_MIXER.md`.
- **Photon/Scoopex** — *P61* (formato y playroutine 6.1), `demoscene-repo-orig/lib/libp61`.
- **Frank Wille (phx)** — *ProTracker playroutine 6.4* (`ptplayer`), dominio público.
- **Arnaud Carré (Leonard/Oxygene)** — *LightSpeedPlayer (LSP)*.
- **agermose** — división sin signo 32/32 usada por los plugins del mixer.
- **h0ffman, nivrig, KaiN, Jobbo, McGeezer** — AmigaGameDev Discord (apoyo al mixer).

### Input

- **ACE (Amiga C Engine)** — referencia de decodificación del joystick
  (`eng/platform/amiga/input_poll.hpp`).
- **Sevgi_Engine** — referencia de entrada/CD32 (protocolo `POTGO`).

### Gráficos / efectos demoscene

- **demoscene-repo / demoscene-repo-orig** — rutinas asm portadas (`support/`:
  c2p, fuego, depacker) y librerías de referencia. Procedencia detallada en
  `demos/effects/`.

### Ejemplos y assets del mixer original

- **Roald Strauss** — música de los ejemplos del mixer.
- **freesound.org** — efectos de sonido de ejemplo.
- **Henrik Erlandsson** — código de arranque de los ejemplos.

### Referencia técnica

- **Commodore Amiga Hardware Reference Manual** (3.ª ed., `reference/ahrm/`).
- **amiga-bootcamp** (técnicas y hardware, repo hermano).

### IA de juego y diseño

- **A. Alex** — *Using GOAP for Advanced Gaming AI Techniques*
  (<https://arnauld-alex.com/using-goap-for-advanced-gaming-ai-techniques>): referencia del
  planificador GOAP (`eng/ai/planning/goap.hpp`), basado en el de *F.E.A.R.* (Orkin).
- **Recast & Detour** (<https://github.com/recastnavigation/recastnavigation>): referencia
  para la futura versión lite de navmesh en `eng/ai/navigation/`.

## Dónde va cada documento nuevo

| Si el documento trata de... | va en... |
|-----------------------------|----------|
| Diseño, API, drivers, memoria del engine C++ | `engine/architecture/` |
| IA de juego y técnicas de diseño (referencia vs. plan) | `engine/architecture/` (estado) + `guides/roadmap/` (plan) |
| Arquitectura o roadmaps del engine en C (histórico) | `engine/c-engine/` |
| Efectos demoscene y qué enseña cada demo | `demos/effects/` y README de la demo |
| Pipeline de tiles/EHB e informes IA | `demos/tile-pipeline/` |
| Tutoriales por género (plataformas, shooters, CRPG, beat-em-up, puzzles) y base de assets/Tiled/ficheros | [Tutoriales por género](engine/manual/01_tutoriales/generos/README.md) (índice en `engine/manual/README.md` y `01_tutoriales/README.md`) |
| Huecos y roadmap por género 2D | [ROADMAP_GENEROS_2D.md](guides/roadmap/ROADMAP_GENEROS_2D.md) (índice en `guides/roadmap/README.md`) |
| Documentación de herramientas | `tools/` |
| Registros, DMA, chipset, ABI, loader del Amiga | `reference/amiga/hardware/` |
| Una técnica concreta de composición/efecto | `reference/amiga/techniques/` |
| Atari ST (futuro) / Megadrive (futuro) | `reference/atarist/` / `reference/megadrive/` |
| Compilar, toolchain, artefactos, ADF/HDF | `build/` |
| WinUAE, MCP, canal lateral, perfiles, hot-reload | `emulation/` |
| Depuración (gdbserver, breakpoints, DAP/MI/RSP) | `debugging/` |
| Validación automática de frames/píxeles | `testing/` |
| Procesos, agentes IA, runbooks | `guides/methodology/` |
| Roadmaps de desarrollo activos | `guides/roadmap/` |
| Batería de estrés de sprites HW y BOBs con movimiento a 50 fps, matriz 3/4/5 bitplanes y EHB, gates de secuencia y visión local | `guides/roadmap/stress-sprites-bobs-roadmap.md` |
| Optimización 68000/C++ | `guides/optimization/` |
| Fuentes externas (manuales, cursos) | `reference/` |
| Notas históricas sin limpiar | `legacy/` |
| Operación IA, Ollama, evidencias y mapa de proyectos | `ai-dev-environment/` |
| Contrato operativo diario, AGENTS expandido histórico y playbooks por tarea | `AGENTS.md`, `ai-dev-environment/agents-referencia-interna.md`, `ai-dev-environment/playbooks-operativos.md` |
| Navegación IA → documentación (qué leer antes de cada tarea) | `ai-dev-environment/DOC-MAP-PRINCIPAL.md` |

> **Documentos nuevos → enlazarlos SIEMPRE en la tabla «Dónde va cada documento nuevo» de este índice** (es la única tabla de destino; `STRUCTURE.md` §10.1 remite aquí). Si además es regla dura de dominio, añadir fila en `AGENTS.md` §4; si un programador lo buscaría por tarea, en `DOC-MAP-PRINCIPAL.md` §3. Un documento sin enlace desde este índice se pierde para futuras sesiones.
