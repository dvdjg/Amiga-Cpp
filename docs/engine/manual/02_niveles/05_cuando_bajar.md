# Cuándo bajar de capa (y cómo volver)

Regla de oro: **empieza siempre en el contrato D** (`run_game` o `run_stage_game`). Baja de capa solo cuando la intención no se pueda expresar arriba; si bajas, documenta el motivo y vuelve a la capa superior en cuanto la necesidad quede resuelta. Si la necesidad es repetible, la respuesta correcta es añadir una abstracción al engine, no dejar plomería en el juego.

```
¿Qué necesito?
│
├─ Jugar con escenas, sprites, HUD, audio por nombre, assets por nombre
│     └─ Capa 1: contrato D (run_game + Scene/Screen) ─────────────► 700_arkanoid
│
├─ Fondo con scroll/parallax o mundo de tiles sin Screen planar
│     └─ Capa 1: contrato D de escenario (run_stage_game + BackgroundLayer) ─► 228
│
├─ Controlar el motor de tiles/DPF, mapa, actores y cámara
│     └─ Capa 3: stage_begin_dpf + TilemapWorld/DpfWorld ───────────► 228 (DPF), 500
│
├─ Aportar un efecto declarativo (gradiente, paleta, barra, scroll fino)
│     └─ Capa 1: GameDisplay/FrameEffects/BackgroundLayer
│
├─ Medir o limitar el coste del frame
│     └─ Capa 2: app.frame_budget() y EffectCaps; optimizar en la capa que corresponda
│
├─ Usar servicios agrupados de hardware (Blitter, Copper, memoria, raster)
│     └─ Capa 2/3: app.device(), eng::field, eng::scene, eng::graphics (demos)
│
└─ Escribir/registrar registros, DMA o una técnica nueva de chipset
      └─ Capa 4: backend/plataforma + docs/reference/ahrm, WinUAE-DBG
```

## 1. Árbol de decisión detallado

| Situación | Dónde se resuelve | Qué usar | Qué no hacer |
|---|---|---|---|
| Quiero una pantalla de título, juego y game over. | Capa 1 | `Scene`, `push_scene`, `set_scene`, `pop_scene`. | Llevar el estado con banderas globales o crear escenas con heap. |
| Quiero pintar rectángulos, texto, sprites o una `SpriteLayer`. | Capa 1 | `app.screen()` + `Screen`, `screen.bobs(layer)`, `app.present()`. | Mezclar `Screen` con `StageSurface` en la misma escena. |
| Quiero un fondo con scroll o parallax. | Capa 1 de escenario | `run_stage_game`, `BackgroundLayer`, `StageSurface`. | Llamar a `run_game` y copiar bitmaps a mano en el juego. |
| El juego necesita dueño del mapa de tiles, actores y cámara DPF. | Capa 3 | `stage_begin_dpf(app)` + `TilemapWorld`/`DpfWorld`; ver `228_parallax_stage`. | Declarar registros o Copper en el juego. |
| El efecto necesita paleta por línea o scroll fino. | Capa 1 declarativa | `GameDisplay::gradients`, `app.set_frame_effects`, `app.set_fine_scroll`. | Escribir `COLORxx`, `BPLCON1` o `COP1LC` en el juego. |
| Quiero reproducir música y SFX. | Capa 1 | `app.define_sfx`, `app.play_sfx`, `app.play_music`, `app.stop_music`. | Llamar a `SfxMixer`, `PtPlayer` o reservar canales en el juego. |
| Quiero leer el estado de entrada. | Capa 1 | `app.input()` (`pad0`, `pad1`, `mouse`, `key`). | Leer registros de CIA/joystick o activar la IRQ a mano. |
| Quiero saber si el frame cabe o degradar calidad. | Capa 1/2 | `app.frame_budget()`, `effect_caps()`, `resolve_background_layer`. | Medir fps dentro del juego o asumir que un backend tiene scroll HW. |
| Necesito un servicio de hardware que la API no expone. | Capa 2/3 primero | `app.device()` o el motor correspondiente; si falta, añadir abstracción al engine. | Incluir `backend.hpp` en la lógica del juego o tocar registros desde `update`. |
| Necesito una técnica nueva de chipset o depurar un fallo de hardware. | Capa 4 | Backend + `docs/reference/ahrm/` + fuente de WinUAE-DBG; documentar `fichero:línea`. | Experimentar a ciegas sobre el juego complejo; leer antes la skill [amiga-chipset-debug](../../../../.opencode/skills/amiga-chipset-debug/SKILL.md). |

## 2. Cómo se sube de vuelta

1. **Aísla la necesidad en una abstracción de dominio:** si el juego tuvo que usar un detalle del motor, pregúntate cómo lo pediría otro juego (por ejemplo, `BackgroundLayer` en vez de configurar un playfield).
2. **Añádela a la capa que corresponda:** vocabulario en `game_api_types.hpp`/`game_api.hpp` si es pública; resolvedor en la capa 3 si depende de capacidades; implementación en la capa 4 o en el motor si toca hardware.
3. **Haz que el juego vuelva a la capa 1:** sustituye la llamada interna por la intención nueva y deja el ejemplo real como consumidor de referencia.
4. **Valida en los dos extremos:** test host de contrato y captura/visión en Amiga si cambia el render; actualiza el `VALIDATION.md` de la demo y la documentación de la capa.

## 3. Señales de que estás bajando mal

- El juego nombra `AmigaBackend`, `MemoryManager`, `BPLCON0`, `DMACON`, `CopperIntent`, `FramePlan`, `XlimitedScene` o `FlatScrollLayer` en `update`/`render`.
- El juego reserva Chip RAM a mano para un sprite o un fondo que podría ser un asset del manifiesto.
- El juego llama a `screen()` en un escenario de `run_stage_game` o usa `StageSurface` en uno de `run_game`.
- Un cambio de efecto obliga a duplicar código en cada juego en vez de tocar el resolvedor o el motor.
- Un fallo se intenta arreglar en la demo sin reproducirlo antes en una sonda mínima.

## 4. Documentos de apoyo

- [API completo de intenciones](01_api_completo_de_intenciones.md): qué se puede pedir en la capa 1.
- [Runtime y hosts](02_capa_runtime_y_hosts.md): cómo se conduce el juego por dentro.
- [Motores y planificación](03_capa_motores_y_planificacion.md): quién materializa cada intención.
- [Plataforma y backend](04_capa_plataforma_y_backend.md): dónde termina el engine y empieza la máquina.
- [PUBLIC_API.md](../../../engine/architecture/PUBLIC_API.md) y [display-hosts.md](../../../engine/architecture/display-hosts.md): principios y contrato de hosts.
- [Tutorial 03](../01_tutoriales/03_primer_juego_contrato_d.md) y [Tutorial 04](../01_tutoriales/04_escenario_scroll_parallax.md): ejemplos guiados.

Volver a [niveles de abstracción](README.md) o al [índice del manual](../README.md).
