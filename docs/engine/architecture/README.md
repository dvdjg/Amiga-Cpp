# Arquitectura del engine

Diseño del **engine C++23 para Amiga 500** de este repositorio. Todo lo relativo al engine
en C del repo hermano (`Cursor-Amiga-C`) está en [../c-engine/](../c-engine/README.md).

## Documentos

| Documento | Contenido |
|-----------|-----------|
| [ROADMAP_ENGINE_CPP_AMIGA500.md](../../guides/roadmap/ROADMAP_ENGINE_CPP_AMIGA500.md) | Hoja de ruta inicial del engine C++ por fases (0-12) y libreta de diseño; **histórica** (vigente: `ROADMAP_UNIFICADO.md`). |
| [API_ERGONOMICS.md](API_ERGONOMICS.md) | **Criterios del usuario para la ergonomía del API**: la app no arranca la máquina ni repite `SysBase`/run-status, cero números mágicos (enums y valores por defecto), vocabulario de intención, declarar qué no cómo, reutilización y checklist al diseñar API nueva. |
| [CODING_STYLE.md](CODING_STYLE.md) | Restricciones y estilo: `gnu++23`, sin exceptions, sin RTTI, sin asignación dinámica en gameplay. |
| [MATH_LIBRARY.md](MATH_LIBRARY.md) | Modelo de la librería de matemáticas genérica: `Fixed<Repr,Exp,Policy>`, `Vec`/`Mat`/`Affine`, escalar como parámetro de plantilla. |
| [3D_PHYSICS.md](3D_PHYSICS.md) | **Física 3D realista en A500**: opciones (cinemática de estados, cuerpos rígidos arcade, SAT-3D de OBB, proxy de colisión), costes medidos por kernel y opción preferida por hitos. |
| [3D_GAME_API_REFERENCE.md](3D_GAME_API_REFERENCE.md) | **Referencia actual de la API 3D**: Scene, ModelTable, Model3D v1/v2, renderer, fisica compuesta/articulada y convenciones. |
| [3D_GAME_ARCHITECTURE.md](3D_GAME_ARCHITECTURE.md) | Arquitectura objetivo de juego 3D: pipeline de cámara/clipping, raster planar por n-gons/spans, escena, colisión, física, rigging, LOD y perfiles de optimización. |
| [MODEL3D_ASSET_FORMAT.md](MODEL3D_ASSET_FORMAT.md) | Especificación propuesta JSON→UAF-R para geometría, materiales de paleta/trama, rigging, keyframes y codecs fixed para Amiga. |
| [SCENE_COMPOSITION.md](SCENE_COMPOSITION.md) | **Composición de escenas**: modelo de tres planos (recursos / programa de Copper / comportamiento), etapas + presets + handles de parcheo, y por qué el CRTP/la familia de drivers sobran. |
| [SCALAR_LIBRARY.md](SCALAR_LIBRARY.md) | **Estructura de la librería escalar-independiente**: capas (algoritmo genérico ↔ rasgos ↔ escalar concreto ↔ backend), `numeric_traits` y guards de límites en compilación, límites por algoritmo. |
| [EXPRESSION_TEMPLATES.md](EXPRESSION_TEMPLATES.md) | **Expression templates lite** (`eng/core/math/expr.hpp`): árbol en compilación, evaluación única, `converter` para `Fixed`, fusión por componente de `Vec`/`Mat` y sus límites. |
| [TEMPLATE_LIBRARY.md](TEMPLATE_LIBRARY.md) | **Librería de plantillas de utilidades** (`eng::util`): rasgos, `<bit>`, algoritmos sobre `Span` y contenedores de capacidad fija sin STL ni heap. |
| [MINIFLOAT16.md](MINIFLOAT16.md) | Escalar de coma flotante de 16 bits `MiniFloat16` para 68000: formato 1\|5\|10, rango/precisión, rangos seguros de uso y coste. |
| [GRAPHICS_DRIVERS.md](GRAPHICS_DRIVERS.md) | Modelo de drivers gráficos (estrategia de composición), `EhbScene` implementado y drivers planificados. |
| [MEMORY_MODEL.md](MEMORY_MODEL.md) | Modelo de memoria del perfil `A500_1MB_Slow`: bancos persistentes, scratch y transición desde arenas. |
| [MEMORY_OWNERSHIP.md](MEMORY_OWNERSHIP.md) | Política de ownership, reservas DMA, destrucción y unificación de asignadores; deuda abierta en MEM-001..MEM-010. |
| [FAST_RAM_POLICY.md](FAST_RAM_POLICY.md) | Uso preferente de Fast para CPU, pila de arranque, estáticos/HUNK y segmentos de librerías dinámicas. |
| [HARDWARE_AND_ROM_KERNEL_POLICY.md](HARDWARE_AND_ROM_KERNEL_POLICY.md) | Política close-to-metal: cuándo usar hardware directo y cuándo el ROM kernel. |
| [RETRO_ENGINE_API_BENCHMARK.md](RETRO_ENGINE_API_BENCHMARK.md) | Benchmark de APIs retro (ACE, Scorpion, UAF) para orientar la API objetivo del engine. |
| [XYLIMITED_ALGORITMO_GENERICO.md](XYLIMITED_ALGORITMO_GENERICO.md) | Algoritmo XYLimited/corkscrew en términos de plataforma (independiente de Amiga), invariantes del anillo y crítica del diseño del API (scroll vs Scene vs HUD). |
| [PLAYFIELD_SCROLL_ARCHITECTURE.md](PLAYFIELD_SCROLL_ARCHITECTURE.md) | **Modelo objetivo** de playfields y scroll: separación algoritmo ↔ superficie ↔ composición ↔ mapping Amiga (`Playfield<N>`, `PlaneView`, estrategias, `DisplayComposition`). Contrato de refactor. |
| [DISPLAY_COMPOSITION.md](DISPLAY_COMPOSITION.md) | **Contrato de buffers y copper**: las tres granularidades (display / un plano / solo copperlist), `scene::compose` con `SceneResources.buffers` como capa de buffers, el modo `SceneMode::CopperChunky` (sin bitplanes) y el supervisor `copper::Plan`. |
| [FAST_SCROLL.md](FAST_SCROLL.md) | **Política de scroll rápido** (modo Sonic/Superfrog): `Fill` (`Progressive`/`TileBurst<N>`/`StripPrerender<C>`), `GuardPolicy`, dirección laceda a frontera de tile, tear-free y presupuesto. |
| [PLANE_BOB_LAYER.md](PLANE_BOB_LAYER.md) | Capa `PlaneBobLayer` para BOBs opacos de un plano: padding, borrado de huella previa, plano destino y grupos atómicos opcionales; demo 210 y límites medidos. |
| [PUBLIC_API.md](PUBLIC_API.md) | Principios de la **API pública**: la aplicación no ve hardware; planner que deduce la composición; tipos fuertes, handles, errores sin excepciones, init/frame. |
| [PUBLIC_GAME_API.md](PUBLIC_GAME_API.md) | **API de juego** ([tutorial por intenciones](../../guides/INTENTION_API_TUTORIAL.md)): `eng::App`/`eng::Screen` (`eng/api/game.hpp`) sobre lo que ya existe, con el mapeo desde el API interno; regla prioritaria: intuitivo, simple y sin restringir funcionalidad. |
| [GAME_API_V1_SPEC.md](GAME_API_V1_SPEC.md) | **Contrato D de juego 2D v0.1 (congelado)**: superficie pública de `eng/api/game_api.hpp` (ciclo de vida, dibujo, sprites, mundo/cámara, entrada, audio por nombre, assets tipados por manifiesto, utilidades), firmas exactas, semántica, errores, política de audio y ejemplos compilables de `tests/contract/api_v1/`. |
| [ROADMAP_API_COHERENCE.md](../../guides/roadmap/ROADMAP_API_COHERENCE.md) | **Coherencia de la API**: auditoría contrastada con código; `App`/`Device`/`Screen`/assets aún filtran interfaces internas y faltan capas/planner de juego. Fases de limpieza abiertas; la fachada no es todavía API final. |
| [EFFECT_MODEL.md](EFFECT_MODEL.md) | **Modelo de efectos (diseño)**: contrato `Effect`, familias `DisplayEffect`/`RenderEffect`, composición en la escena, propiedad de banda y presupuesto por efecto. |
| [PORTABLE_INTENTS.md](PORTABLE_INTENTS.md) | **Intenciones portables y resolución por máquina**: el juego pide efectos de alto nivel, el core decide la técnica por backend (Amiga/ST/Mega Drive/Neo Geo), capacidades y fallbacks, y modelo sin framebuffer. |
| [display-hosts.md](display-hosts.md) | **Hosts de display portable y contrato de escenario D**: costuras reales de `App` y de los motores de scroll/DPF (`BitmapStage`, `TilemapWorld`, `DpfWorld`, `XlimitedScene`, `FineScroll`), contrato `StageSurface`/`StageGame`/`run_stage_game`, reglas de convivencia con `run_game` y frontera de plataforma. |
| [INTERNAL_TYPE_SYSTEM.md](INTERNAL_TYPE_SYSTEM.md) | **Sistema de tipos internos** (tipo Rust): vistas con tag de dominio (`Bytes`/`Words`), unidades fuertes, direcciones/base, handles; auditoría de punteros crudos y frontera `unsafe` en el backend. |
| [SCENE_AND_RESOURCES.md](SCENE_AND_RESOURCES.md) | Escena **retenida** (fuente única de recursos), **modelo de ocupación** (headroom/can_add), introspección de depuración y **representación de actores** (sprite/BOB/playfield) elegida por el engine. |
| [CONTENT_AND_TILEMAP.md](CONTENT_AND_TILEMAP.md) | Contenido de alto nivel: **motor de tiles** (`Tileset`/`TileSource`), **mundo disperso** (chunks + streaming), **sprites/animaciones** y **audio**, con el pipeline de assets. |
| [TILED_MAP_RUNTIME.md](TILED_MAP_RUNTIME.md) | **Modelo objetivo de mapas Tiled**: niveles N0–N4, cooker host, `MapBundle`, contratos internos (`LayerCellSource`/`TileResolver`/`TilePageProvider`/`MapPresenter`), API de intenciones `eng::Level` y composición A500 (`Baked`/`Base`/`Overlay`/`Occluder`/`Parallax`). |
| [PROCEDURAL_BITMAPS.md](PROCEDURAL_BITMAPS.md) | **Bitmaps procedurales** (`eng::gfx::proc`): texturas orgánicas tileables, atlas de materiales con variantes y paleta de 16, capas por altura y terreno modular (piezas Wang + pintor) — generación en carga, test `HOST-442`. |
| [ROADMAP_TILED_WORLD_SUPPORT.md](../../guides/roadmap/ROADMAP_TILED_WORLD_SUPPORT.md) | Plan por fases para importar proyectos Tiled soportados, cocinar tilesets/capas, composición por capas e isométrico con streaming. |
| [PIXEL_ART_2D_ISOMETRIC.md](PIXEL_ART_2D_ISOMETRIC.md) | Arquitectura objetivo de juegos pixel art 2D/isométricos: colisiones, movimiento, física opcional, mecanismos y edición de escenario. |
| [WORLD_FORMAT.md](WORLD_FORMAT.md) | **Formato de mundo incrustable**: chunk `WorldMap` sobre UAF-R, directorio de chunks ordenado + celdas de índice de banco; mapeo a `SparseTileMap`/`StreamingWorldMap`/`TileMapView` y pipeline `pack-world.mjs`. |
| [STREAMING_LOADER.md](STREAMING_LOADER.md) | **Diseño del Loader** de chunks: preload a RAM, `trackdisk.device` y trackloader de hardware (CIA-B + Paula Disk DMA + decode MFM), doble buffer de pista e integración con `ChunkCache`. |
| [RESOURCE_SYSTEM.md](RESOURCE_SYSTEM.md) | **Recursos** (`eng::res`): caché de assets con presupuesto, prioridad, refcount y desalojo LRU sobre la E/S asíncrona; **DynLoader** de código relocatable (`.englib`) y fachada `Resources`. Plan en `../../guides/roadmap/ROADMAP_RESOURCES.md`. |
| [RESOURCE_METRICS.md](RESOURCE_METRICS.md) | **Métricas de recursos y trazas**: `eng::debug::MetricsWriter`, bloque `g_eng_metrics`, contadores por frame, anillo de eventos, `TilePatchStats` y lectura host con `metrics-report.mjs`; build normal sin coste. |
| [FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md](FILE_SYSTEM_AND_DYNAMIC_LIBRARIES.md) | Arquitectura objetivo de VFS, requests asíncronos, `.engz`/ZX0, HUNK, política de memoria y ciclo de vida de librerías dinámicas. |
| [CIRCULAR_VS_XLIMITED.md](CIRCULAR_VS_XLIMITED.md) | Comparativa canónica del modelo circular frente al XLimited interleaved (geometría 352/384, plane-shift, saveword). |
| [ENGINE_DESIGN.md](ENGINE_DESIGN.md) | Diseño integral del engine: capas, entidades y dependencias para un juego completo (gráficos, E/S, sonido, música, escena, assets, ciclo de vida), encaje de demoscene-repo/amiga-bootcamp/ACE/Sevgi y plan de conversión del sistema actual. |
| [VISUAL_EFFECT_SPRITE_DESIGN.md](VISUAL_EFFECT_SPRITE_DESIGN.md) | Parte gráfica/efectos del diseño: `Visual`, `CopperIntent`, `HwSpriteTemplate` y concept `Effect`; mapa de layers de display, simetría actor/playfield. |
| [OBJECT_SYSTEM.md](OBJECT_SYSTEM.md) | **Sistema de objetos**: representación (sprite/BOB/CPU/capa) y su degradación, políticas de transparencia y de fondo (save-under), necesidades de Copper ancladas al objeto y su fusión, algoritmos (multiplexado, anillo, clip) y presupuesto. |
| [SPRITE_DIRECTOR.md](SPRITE_DIRECTOR.md) | **Fachada por intención** (`SpriteDirector`): `VisualId`/`SceneAssets`, `SpriteHint`, simple+compuesto con ledger compartido, gap, `BandPalette` con scroll, `SpriteLoadReport`/`SpriteBudget`, preflight `constexpr`, presentación y límites. |
| [DPF_WORLD.md](DPF_WORLD.md) | **Mundo DPF de juego** (`scene::DpfWorld`): fachada nivel A que posee BG con scroll + capa FG + actores y registra capa/pasada en `App`; mapa de llamadas, gestión de hardware y medición en la Caverna. |
| [SPRITE_CHANNEL_WINDOWS.md](SPRITE_CHANNEL_WINDOWS.md) | **Sprites hardware por ventanas de reprogramación**: reparto de los 8 canales entre *ventanas* (intervalos en que un grupo de canales se reprograma para un fondo con técnicas distintas Layer / Risky Woods / Free Form), el ledger canal × intervalo (`SpriteChannelLedger`/`SpriteChannelWindow`), attached de 15 colores, animación del bitmap y API unificada sprite/BOB. |
| [RASTER.md](RASTER.md) | **Rasterizado CPU/Blitter tras `Surface`**: seam `field::Rasterizer`, `RasterOp` (operaciones lógicas), `RasterCaps`/`RasterPolicy`, `CpuRaster`/`BlitterRaster` y selección desde el backend. |
| [AUDIO_MIXER.md](AUDIO_MIXER.md) | Audio Mixer 3.7 de Photon integrado de forma nativa: requisitos de muestras preprocesadas, capacidades, configuración, API, preprocesado y rendimiento. |
| [MUSIC_PLAYER.md](MUSIC_PLAYER.md) | Reproductores de música (ptplayer/P61/AHX): estado de importación, API y convenio mixer+música. |
| [GAME_AUDIO.md](GAME_AUDIO.md) | Capa de audio de juego (`GameAudio`/`SampleBank`): política de voces y ducking, **modos de audio y reparto de canales** (`AudioMode`), integración con el mini-SO y guía para generar música y sonidos desde herramientas externas. |
| [AUDIO_STREAMING.md](AUDIO_STREAMING.md) | **Streaming digital desde disquete**: compresión (ZX0/aPLib/Delta+RLE) y formato AUZX, doble/triple buffer en Chip, IRQ de Paula y descompresión en tarea de fondo. |
| [C2P_BLITTER.md](C2P_BLITTER.md) | C2P (chunky→planar) por Blitter: las 13 fases del C2P 4bpp de `fire-rgb`, minterms (`0xE4`/`0xD8`), máscaras `BLTCDAT`, síncrono vs interrupción de blit y API del engine. |
| [BACKGROUND_TASKS.md](BACKGROUND_TASKS.md) | Tareas de fondo cooperativas (`eng::task::BackgroundQueue`): progreso/rendimiento baratos, adaptación de carga por `vpos`, prioridad al bucle principal y drenado en el hueco de VBlank. |
| [MINI_OS_MESSAGE_LOOP.md](MINI_OS_MESSAGE_LOOP.md) | **Mini-SO de mensajes** (`eng::os` + `eng::ui`): puerto de mensajes IRQ-safe, señales, productores (VBlank/input/disco/timers), prioridad, **VBlank latched** y despacho por tabla; bucle de aplicación reactivo sin espera activa. Plan en `../../guides/roadmap/ROADMAP_MINI_OS.md`. |
| [MINI_OS_INPUT.md](MINI_OS_INPUT.md) | **Mini-SO: entrada de hardware → mensajes**: ratón (`JOY0DAT`+CIA/POTINP), joystick (`JOY1DAT`), pad CD32 (`POTGO`/`POTINP`) y teclado (CIA-A serie), según el AHRM; reutiliza `input_poll`/`InputAggregator`. |
| [MINI_OS_TIME.md](MINI_OS_TIME.md) | **Mini-SO: tiempo y timers**: fuentes (VBlank/CIA/TOD/beam), `TickClock` de µs sobre CIA-B, `ScopedTimer`, `TimerService` (frames/µs) → `MsgType::Timer` y one-shot de CIA. |
| [MINI_OS_IO.md](MINI_OS_IO.md) | **Mini-SO: E/S asíncrona y streaming**: `dos.library`/`trackdisk`, `IoNotify`, `FileDone`/`FileError`, doble/triple buffer para audio desde disquete y footprint. |
| [MINI_OS_TASKS.md](MINI_OS_TASKS.md) | **Mini-SO: tareas asíncronas de fondo** (`eng::os::TaskSystem`): ciclo de vida, scheduler de idle, `request_preempt`/`yield_if_preempt`, cola propia por tarea y tareas-corrutina (`co_await`). |
| [GUI_LIBRARY.md](GUI_LIBRARY.md) | **Librería GUI para juegos** (`eng::ui`): primitivas de chrome sobre `Surface`, tema/branding, widgets, eventos, foco, dirty rects y ventanas con **compositor y backing store** (mover/redimensionar sin invalidar vecinas). Plan en `../../guides/roadmap/ROADMAP_GUI.md`. |
| [GUI_COMPLETENESS.md](GUI_COMPLETENESS.md) | Arquitectura objetivo para completar la GUI: ciclo de widgets, eventos, captura, acciones, edición de texto y política CPU/Blitter/Copper. |
| [HUD_SYSTEM.md](HUD_SYSTEM.md) | **HUD de juego** (`eng::hud`): modelo portable de medidores, contadores, rejillas, slots y arrastre; regiones `Band`/`Overlay`/`Screen` con presupuesto; *hit-test* y presentación sobre `CanvasPlayfield`, sprites y Copper sin duplicar el compositor. Plan en `../../guides/roadmap/ROADMAP_HUD.md`. |
| [ENGINE_STRUCTURE_REVIEW.md](ENGINE_STRUCTURE_REVIEW.md) | **Revisión de la estructura y decisiones aceptadas**: `DrawTarget` (objetivo de dibujo), `eng::Box` (rect único), familia de playfields, fachada `eng/api/`, tipos preparados de Blitter en `eng::graphics`; y pendientes (`BlitJob` por tipo, desambiguar `scene`). |
| [PLATFORM_LAYERS.md](PLATFORM_LAYERS.md) | **Capas de plataforma y contrato de backend**: los tres anillos (dominio / vocabulario de chipset / backend), qué es común a todo Amiga y qué es OCS/AGA, y cómo se acopla una plataforma nueva (Atari ST, Megadrive). |
| [HEADER_POLICY.md](HEADER_POLICY.md) | **Política de cabeceras**: header-only por defecto, cuándo usar `.cpp`, prerrequisito de `build-host-lib.sh` y partir cabeceras gigantes por tema. |
| [GAME_AI_LIBRARY.md](GAME_AI_LIBRARY.md) | IA clásica de videojuego (`eng::ai`): planificación GOAP, decisión, navegación, steering y percepción. |
| [GOAP_EXTENDED.md](GOAP_EXTENDED.md) | **GOAP ampliado** (`eng::ai`+`eng::sim`): estado híbrido hechos+niveles, acciones con `target` y coste dinámico, *anytime* con presupuesto, caché con invalidación selectiva, plan coordinado y HTN ligero. Diseño objetivo (adopción en G7). |
| [SIM_ECOSYSTEM.md](SIM_ECOSYSTEM.md) | **Ecosistema vivo** (`eng::sim`): criaturas con necesidades, personalidad, mente afectiva, relaciones y sociedad; LOD abstracto/realizado, tick escalonado y decisión por utilidad. |
| [RPG_LAYER.md](RPG_LAYER.md) | **Capa RPG/CRPG** (`eng::rpg`): núcleo de mundo sobre `eng::sim` (hechos persistentes, objetos tipo+instancia, inventario/equipo, atributos derivados, reloj, save por componente — M0 implementado, HOST-454…457) y motores objetivo (progreso, conflicto, sociedad/economía, narrativa) con políticas de plantilla. Plan: [ROADMAP_RPG.md](../../guides/roadmap/ROADMAP_RPG.md). |
| [ADVENTURE_LAYER.md](ADVENTURE_LAYER.md) | **Capa de aventura gráfica** (`eng::adv`): runtime de verbos, walkboxes y cámara de mundo, diálogo y director, y **Stage Composer** (capas/parallax/spr-layer/EHB, Copper Score y presupuesto con degradación) reutilizando el kernel `eng::rpg`; guiones C++ AOT + tablas ROM (sin VM en el objetivo). Planes: [ROADMAP_ADVENTURE.md](../../guides/roadmap/ROADMAP_ADVENTURE.md) e [ROADMAP_ADVENTURE_IMPORT.md](../../guides/roadmap/ROADMAP_ADVENTURE_IMPORT.md). |
| [BOARD_GAME_AI.md](BOARD_GAME_AI.md) | **Motores de tablero** (`eng::board`): ajedrez y Go 9×9 con footprint de 20 kB–1 MB, búsqueda adversaria, conocimiento en disquete y explicación NLG ES/EN. |
| [PARALLEL_AND_THREADS.md](PARALLEL_AND_THREADS.md) | **Concurrencia** (`eng::parallel`): hilos, mutex, atómicos, condición y cancelación abstractos (no-ops en m68k, `std::` en el host) para optimizar en plataformas multinúcleo sin romper el Amiga. |
| [HARDWARE_INVENTORY.md](HARDWARE_INVENTORY.md) | **Inventario de hardware** (`eng::hw`): `probe()` sondea CPU/FPU, chipset (OCS/ECS/AGA), Akiko/C2P, Kickstart, RAM por tipo, display (lo declara la app) y puertos; consultas de capacidad y heurísticas puras. |
| [COHERENCIA_DE_SETUP.md](COHERENCIA_DE_SETUP.md) | **Coherencia de configuración**: que una incoherencia (BPLCON0 vs planos, offset que rebasa su bloque, WAIT que retrocede, servicio rechazado) no llegue a pantalla; tres capas (compilación con `[[nodiscard]]`+`-Werror`, validadores puros `eng::setup`, tests host 441) y el catálogo de casos. |

## Puntos de entrada del código

- Bucle del engine: `engine/include/eng/engine.hpp` (`update -> wait_vblank -> render`).
- Backend Amiga: `engine/src/platform/amiga/amiga.cpp`.
- Headers del engine: `engine/include/eng/` (core, memory, graphics, scene, platform, debug).

## Histórico

El historial de decisiones y los documentos del anterior engine en C viven en
[../c-engine/](../c-engine/README.md). Si una propuesta de este repo evoluciona, empieza en
esta carpeta; si es una lección del proyecto C, enlázala desde `c-engine/`.
