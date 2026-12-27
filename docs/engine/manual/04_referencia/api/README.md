# Referencia — `api/` (la fachada)

El módulo `eng::api` (`engine/include/eng/api/`) es **lo único que un juego necesita incluir**. Su
cabecera de entrada es `api.hpp` (reexporta todo sin definir tipos nuevos).

| Cabecera | Contenido |
|---|---|
| [`game_api.hpp`](../../../../../engine/include/eng/api/game_api.hpp) | **Include único del contrato D**: reúne `game_api_types.hpp`, `display.hpp`, `screen.hpp`, `game.hpp`, `game_api_runtime.hpp` y `game_stage_runtime.hpp`. Ver [API completo de intenciones](../../02_niveles/01_api_completo_de_intenciones.md). |
| [`game_api_types.hpp`](../../../../../engine/include/eng/api/game_api_types.hpp) | Vocabulario D: `Scene`, `Actor`, `SpriteLayer`, `Tilemap`, `Camera`, `World`, `Collision`, `Input`, `GameAssets`, `BackgroundLayer`, `StageSurface`, `FrameEffects` habilitado por `game.hpp`. |
| [`game_api_runtime.hpp`](../../../../../engine/include/eng/api/game_api_runtime.hpp) | `run_game`, `GameApiHost` y `HostBackend` (contrato/host). |
| [`game_stage_runtime.hpp`](../../../../../engine/include/eng/api/game_stage_runtime.hpp) | `run_stage_game`, `StageApp`, `ScrollStageHost`. |
| `api.hpp` | Paraguas de compatibilidad de las fachadas temáticas (`core`, `game`, `render`, `world`, `ui`, `debug`); no es el include del contrato D. |
| [`game.hpp`](game.md) | **`App`** (composition root), `Screen`, `Device`, escenas, memoria, entrada, assets y audio. |
| [`screen.hpp`](screen.md) | `Screen`: contexto de dibujo de alto nivel (`clear`/`fill`/`frame`/`line`/`text`/`sprite`). |
| [`scene.hpp`](scene.md) | Vocabulario de escena (`ScenePlan`/`LayerPlan`/… + estrategias `apply_dpf_plan`/`plan_bands`/`plan_raster_layout`). |
| [`scroll.hpp`](scroll.md) | `ScrollSpec`, `ScrollKind`, `Camera2D`, `TileScroll` (motores de scroll). |
| [`framebuffer.hpp`](framebuffer.md) | `IndexedDisplay<Planes,Buffers>`: framebuffer indexado + C2P. |
| [`display.hpp`](display.md) | `GameDisplay`: descripción del display. |
| [`assets.hpp`](assets.md) | `Assets`: registro/consulta de assets cocinados. |
| [`copper.hpp`](copper.md), [`device.hpp`](device.md) | Servicios de hardware agrupados (`Device`: Blitter/Copper/raster). |
| [`effects.hpp`](effects.md) | Efectos de alto nivel (`CopperChunky`, `Gradient`, `Rotozoom`, `SpriteLayer`, `FineScroll`). |
| [`world_render.hpp`](world_render.md) | Materialización del `World` (capas/actores). |

> Cada página de referencia documenta **propósito, firma, parámetros, retorno y errores** de cada
> método, con `fichero:línea` al fuente (`engine/include/eng/api/*.hpp`).

Volver a [Referencia](../README.md) · [índice del manual](../../README.md).
