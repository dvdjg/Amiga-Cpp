# Niveles de abstracción del API

Esta sección explica las capas del API del engine y su frontera. La regla es empezar por la capa más alta que exprese la intención y bajar solo con un motivo documentado. El **catálogo completo de intenciones** del contrato D está en [01_api_completo_de_intenciones.md](01_api_completo_de_intenciones.md); las capas internas que lo implementan están en los documentos siguientes.

```
Capa 1  Juego (contrato D)       eng/api/game_api.hpp
        run_game / run_stage_game · Scene · Screen · SpriteLayer
        StageApp · StageSurface · BackgroundLayer · GameDisplay
        assets/input/audio por nombre · FrameEffects
                |
                v
Capa 2  Runtime y hosts          GameApiHost · ScrollStageHost · App
        pila de escenas · ciclo init/update/render · hooks · StartError
                |
                v
Capa 3  Motores y planificación  resolvedores · ScenePlan · BitmapStage
        FlatScrollLayer · TilemapWorld · DpfWorld · XlimitedScene
        SpriteDirector · HUD · AudioSystem · memoria tipada
                |
                v
Capa 4  Plataforma y backend     AmigaBackend · run_demo · memory_manager
        Copper/Blitter · VBlank · CIA/Paula · HostBackend (contrato)
                |
                v
        Hardware (Agnus/Denise/Paula/CIA) o host simulado
```

| Documento | Qué contiene | Cuándo leerlo |
|---|---|---|
| [01_api_completo_de_intenciones.md](01_api_completo_de_intenciones.md) | Catálogo completo de la superficie pública del contrato D: arranque, `GameDisplay`, escenas, `Screen`, sprites, mundo, tiles, `BackgroundLayer`, `StageApp`, assets, entrada, audio, efectos, presupuesto y límites. | Para programar un juego o consultar qué API pedir. |
| [02_capa_runtime_y_hosts.md](02_capa_runtime_y_hosts.md) | `GameApiHost`, `ScrollStageHost`, `StageApp`, `App`, pila de escenas, bootstrap de host/contrato y Amiga, propiedad y errores. | Para entender el ciclo de vida y el arranque. |
| [03_capa_motores_y_planificacion.md](03_capa_motores_y_planificacion.md) | `resolve_background_layer`, motores de escenario, `stage_begin_dpf`, sprites, HUD, audio, memoria y degradación. | Cuando el contrato D no llega o quieres saber qué motor se elige. |
| [04_capa_plataforma_y_backend.md](04_capa_plataforma_y_backend.md) | `AmigaBackend`, `run_demo`, `HostBackend`, memoria Chip/Slow/Fast, display, VBlank, hardware directo y cómo añadir un backend. | Para tocar plataforma o depurar arranque/display. |
| [05_cuando_bajar.md](05_cuando_bajar.md) | Árbol de decisión, tabla de situaciones, cómo volver a subir y señales de mal uso. | Antes de bajar de capa o si una demo usa demasiada plomería. |

## API de intenciones y capas internas

El **API de intenciones** es la capa 1: el juego declara `GameDisplay`, escenas, `BackgroundLayer`, sprites, assets por nombre y audio por nombre; el engine elige la técnica. Las **capas internas del API** son la 2 (conducir el contrato), la 3 (elegir y materializar el motor) y la 4 (hablar con la máquina). Un juego normal solo incluye `eng/api/game_api.hpp`; las demos de técnica pueden instanciar `App`/`AmigaBackend` y usar `app.device()` o un motor de escenario con `stage_begin_dpf`.

Ver también [Tutorial 03 — Primer juego con el contrato D](../01_tutoriales/03_primer_juego_contrato_d.md), [Tutorial 04 — Escenario de scroll y parallax](../01_tutoriales/04_escenario_scroll_parallax.md) y la arquitectura de referencia [PUBLIC_API.md](../../../engine/architecture/PUBLIC_API.md).

Volver al [índice del manual](../README.md).
