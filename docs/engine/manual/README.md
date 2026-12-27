# Manual del engine — documentación oficial

Este es el **manual oficial** del engine C++23 para Amiga (y demás plataformas). Es la puerta de
entrada **orientada a aprender y a consultar**: tutoriales guiados de las distintas formas de usarlo,
los **niveles de profundidad/abstracción**, la **referencia completa** de cada módulo (incluidas clases
y plantillas de datos, matemáticas, simulación e IA) y la **arquitectura** con esquemas.

> Documentos de **diseño/decisión** (el *porqué* histórico, roadmaps, bitácoras) viven en
> `docs/engine/architecture/`, `docs/guides/roadmap/` y `docs/debugging/`. **Este manual no los
> duplica**: los **cita** y enlaza (regla de una sola verdad por hecho). Ver §7.

## 1. Cómo leerlo (rutas por lector)

| Si vienes a… | Ruta recomendada |
|---|---|
| **Hacer tu primer juego** | §`01_tutoriales` de arriba abajo → [API completo de intenciones](02_niveles/01_api_completo_de_intenciones.md) |
| **Construir un juego de un género concreto** (plataformas, shooter, CRPG, beat-em-up, puzzles) | [`01_tutoriales/generos/README.md`](01_tutoriales/generos/README.md) + [`ROADMAP_GENEROS_2D.md`](../../guides/roadmap/ROADMAP_GENEROS_2D.md) |
| **Buscar una clase/función** | §`04_referencia/<módulo>` (una sección por módulo) |
| **Entender cómo funciona por dentro** | §`05_arquitectura` (ASCII) + [capas internas del API](02_niveles/README.md) + `docs/engine/architecture/` |
| **Integrar otro runtime** (p. ej. emulador) | `docs/engine/NES_CONSUMER_GUIDE.md` (caso de consumidor externo) |
| **Operar build/run/depuración** | `docs/build/BUILD_AND_RUN.md` + `docs/debugging/system/debug-winuae-v2-guide.md` |

## 2. Roles de cada sección (Diátaxis)

- **`01_tutoriales/`** — *aprender haciendo*: progresivo, de cero a juego, **código funcional** que
  compila (con enlace a la demo real que lo valida).
- **`02_niveles/`** — *las formas de usarlo*: el **API completo de intenciones** (capa 1) y las
  capas internas que lo implementan (runtime/hosts, motores/planificación, plataforma/backend), con
  [cuándo bajar de capa](02_niveles/05_cuando_bajar.md).
- **`03_guias/`** — *cómo hacer X*: recetas por tarea (animar el scroll, colisiones, música…).
- **`04_referencia/`** — *información*: **toda** la superficie del engine, por módulo (clases,
  plantillas, funciones, campos, errores, invariantes), con `fichero:línea` al fuente.
- **`05_arquitectura/`** — *entender*: el modelo de cada subsistema con **esquemas ASCII**.
- **`06_ejemplos/`** — *código funcional* completo, cada uno apuntando a su demo del repo.
- **`07_apendices/`** — glosario, mapa símbolo→página, citas, FAQ, troubleshooting.

## 3. Árbol de directorios

```
docs/engine/manual/
├── README.md                        # este índice / plan maestro
├── 00_introduccion/
│   ├── README.md
│   ├── 01_que_es_el_engine.md
│   ├── 02_filosofia_y_reglas.md            # zero-cost, "la app pide / el engine dispone", sin heap/RTTI
│   ├── 03_mapa_de_modulos.md               # módulos y dependencias
│   ├── 04_arquitectura_de_capas.md         # capas: juego → fachada → motores → backend → hardware
│   └── 05_glosario.md
├── 01_tutoriales/                          # guiados, progresivos; código funcional
│   ├── README.md
│   ├── 01_hola_mundo.md                    # backend + App + start/run
│   ├── 02_bucle_vblank_y_frame.md          # init/update/render, VBlank, frame()
│   ├── 03_primer_juego_contrato_d.md       # game_api.hpp, run_game, Scene, Screen, assets, input, audio
│   ├── 04_escenario_scroll_parallax.md     # run_stage_game, BackgroundLayer, StageSurface, stage_begin_dpf
│   ├── 05_audio_assets_hud_efectos.md      # audio por nombre, assets, HUD, efectos, presupuesto
│   └── generos/                            # tutoriales por género
│       ├── README.md
│       ├── 00_base_assets_tiled_ficheros.md
│       ├── 01_plataformas.md
│       ├── 02_shooters.md
│       ├── 03_crpg.md
│       ├── 04_beat_em_up.md
│       └── 05_puzzles.md
├── 02_niveles/                             # capas del API
│   ├── README.md
│   ├── 01_api_completo_de_intenciones.md   # fachada D completa: qué puede pedir un juego
│   ├── 02_capa_runtime_y_hosts.md          # GameApiHost, ScrollStageHost, App, escenas
│   ├── 03_capa_motores_y_planificacion.md  # resolvedores, motores de escenario, sprites, HUD, audio
│   ├── 04_capa_plataforma_y_backend.md     # AmigaBackend, run_demo, HostBackend, hardware
│   └── 05_cuando_bajar.md                  # árbol de decisión y cómo volver a subir
├── 03_guias/
│   └── README.md                           # índice de guías por tarea (se amplía por pasadas)
├── 04_referencia/                          # UNA SECCIÓN POR MÓDULO — cubre el engine
│   ├── README.md
│   ├── api/                                # fachada: game, screen, scene, scroll, framebuffer, display, assets, copper, device, effects, world_render
│   ├── audio/                              # mixer, music, planner
│   ├── core/                               # types, math, data, util
│   ├── field/
│   ├── graphics/                           # blitter, composition, copper, drivers, effects, palette, planar, tilemap
│   ├── hud/
│   ├── memory/                             # arena, banks, block_pool, manager
│   ├── os/                                 # core, input, io, messages, tasks
│   ├── res/                                # async, cache, code
│   ├── scene/
│   └── ui/                                 # interaction, widgets, windows
├── 05_arquitectura/                        # explicación profunda + esquemas ASCII
│   ├── README.md
│   ├── frame_path.md                       # del update al VBlank: blits, copper, present
│   ├── modelo_de_memoria.md
│   └── sistema_de_tipos.md                 # Bytes/Words/Block<Tag>/Address, frontera raw()
├── 06_ejemplos/
│   └── README.md
└── 07_apendices/
    ├── README.md
    └── mapa_simbolo_a_pagina.md            # fichero:símbolo del engine → página del manual
```

El árbol lista solo documentos existentes; cada página nueva se añade a su README de carpeta y a este índice en la misma pasada. La arquitectura transversal (displays, audio, memoria, mini-SO, HUD, roadmap) vive en `docs/engine/architecture/` y se enlaza desde aquí.

## 4. Convenciones (obligatorias)

1. **Español** con ortografía correcta (tildes, eñes, puntuación). Párrafos en **una línea lógica**
   (word wrap), sin saltos a mitad de frase (regla de `STRUCTURE.md` §10.2).
2. **Esquemas ASCII** siempre que aclaren capas, flujos, buffers, geometrías o zonas de hardware
   (`+---+`, flechas `-->`, cajas). Un diagrama antes que un párrafo largo.
3. **Ejemplo de código funcional**: cada tutorial/guía trae un bloque **completo y compilable**
   (o un fragmento marcado como tal) y **enlaza la demo real** (`demos/…/NNN/`) que lo valida.
4. **Referencias al código fuente**: toda afirmación de referencia cita `ruta:línea` del engine
   (p. ej. `engine/include/eng/api/game.hpp:505`), no «según el engine».
5. **Una sola verdad**: un hecho se describe **una vez**; los demás sitios **enlazan**. La
   *explicación* va en `05_arquitectura/`, la *referencia* en `04_referencia/`, el *diseño/decisión*
   en `docs/engine/architecture/`.
6. **Citas de fuentes**: hardware/registros → `docs/reference/ahrm/` y las fichas de emulador
   (`docs/reference/emulators/`), no se reescriben.

## 5. Cobertura (los 24 módulos) — checklist de referencia

`04_referencia/` debe cubrir **todo** el engine. Estado de la cobertura (a completar por pasadas):

- [ ] `api` (13) · [ ] `core/types` · [ ] `core/math` · [ ] `core/data` · [ ] `core/util`
- [ ] `memory` · [ ] `graphics/planar` · [ ] `graphics/copper` · [ ] `graphics/blitter`
- [ ] `graphics/composition` · [ ] `graphics/tilemap` · [ ] `graphics/effects` · [ ] `graphics/drivers`
- [ ] `field` · [ ] `scene` · [ ] `input` · [ ] `os` · [ ] `res` · [ ] `audio` · [ ] `ui` · [ ] `hud`
- [ ] `hw` · [ ] `debug` · [ ] `cpu` · [ ] `parallel` · [ ] `task` · [ ] `assets` · [ ] `retro`
- [ ] `platform/amiga` · [ ] `ai` (steering/navigation/planning/decision/perception)
- [ ] `sim` · [ ] `board` · [ ] `cards`

> **Alcance**: 542 cabeceras en 24 módulos (conteo a la fecha). El manual es **exhaustivo en
> intención**: ninguna clase ni plantilla del engine queda sin entrada en `04_referencia/`.

## 6. La escalera de aprendizaje (resumen)

```
capa 1 — intenciones (contrato D)   game_api.hpp · run_game/run_stage_game · GameDisplay · Scene
   |                                Screen · BackgroundLayer · StageApp · assets/input/audio por nombre
   v
capa 2 — runtime y hosts            GameApiHost · ScrollStageHost · App · pila de escenas
   |
   v
capa 3 — motores y planificación    resolvedores · BitmapStage · TilemapWorld · DpfWorld
   |                                SpriteDirector · HUD · AudioSystem · memoria tipada
   v
capa 4 — plataforma y backend       AmigaBackend · run_demo · Copper/Blitter · VBlank · HostBackend
```

Regla de oro: **usa la capa más alta que resuelva la intención**; baja solo con motivo (documentado en [02_niveles/05_cuando_bajar.md](02_niveles/05_cuando_bajar.md)). El catálogo completo de la capa 1 está en [02_niveles/01_api_completo_de_intenciones.md](02_niveles/01_api_completo_de_intenciones.md).

## 7. Relación con la documentación existente (no duplicar)

| Doc existente | Rol | Cómo lo usa el manual |
|---|---|---|
| `docs/engine/architecture/*.md` | **Diseño y decisión** (el *porqué*, contratos, roadmaps) | `05_arquitectura/` y `04_referencia/` lo **citan** y enlazan |
| `docs/engine/NES_CONSUMER.md` / `NES_CONSUMER_GUIDE.md` | Caso de **consumidor externo** | Enlazado como ejemplo de integración |
| `docs/guides/roadmap/*`, `docs/guides/methodology/*` | Planes vigentes y método | No entra al manual; enlazado |
| `docs/reference/amiga/*`, `docs/reference/ahrm/*` | **Referencia de hardware** | Citado en `07_apendices/citas_y_fuentes.md` |
| `docs/build/*`, `docs/debugging/*` | Operación (build/run/debug) | Los tutoriales y `07_apendices` enlazan |

## 8. Estado y contribución

El manual se construye **por pasadas**: primero `00_introduccion/` y `01_tutoriales/` (el camino del
principiante), luego `04_referencia/` módulo a módulo, y `05_arquitectura/` a medida que cada
subsistema se consolida. Cada documento nuevo respeta §4 y se indexa aquí.
