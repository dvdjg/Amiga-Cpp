# Capa 4 — Plataforma y backend

La capa de plataforma implementa el contrato que el `App` necesita para ejecutar un juego: memoria por banco, display, toma de pantalla, espera de VBlank, entrada, audio, assets y servicios de hardware. El juego D **nunca la nombra**; como máximo, un `main` de demo instancia su backend o llama a `run_game`/`run_stage_game`, que ya lo hacen por él.

```
Contrato D (juego)
    |
    v
Capa 2: hosts + App  ------------------> pide: display, memoria, audio, assets, input, VBlank
    |
    v
Capa 3: motores + planners ------------> pide: blits Copper/Blitter, paleta, HUD, buses
    |
    v
Capa 4: backend de plataforma ---------> AmigaBackend / HostBackend / perfiles de otras máquinas
    |
    v
Hardware o host:       Agnus/Denise/Paula/CIA (Amiga)   |   framebuffer CPU simulado (host/contrato)
```

## 1. Backends por entorno

| Backend | Fichero | Uso |
|---|---|---|
| `eng::amiga::AmigaBackend` | [platform/amiga/backend.hpp](../../../../engine/include/eng/platform/amiga/backend.hpp) | Backend real de Amiga (formato `ENG_AMIGA`): memoria Chip/Slow/Fast, Blitter, Copper, display, VBlank, audio, entrada y assets. |
| `detail::HostBackend` | [game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) `:307` | Backend mínimo de host/contrato para ejecutar `App` sin emulador; audio y assets simulados y bucle acotado. |
| Backends de otras máquinas | `engine/include/eng/platform/{atari_st,megadrive,neogeo}/` | Por ahora perfiles de `EffectCaps` (`effect_caps.hpp`) y contrato de resolución; no hay backend real en este repo. |

El backend se instancia una sola vez en el `main` de una demo imperativa (`eng::amiga::AmigaBackend backend {}`), se le configura la memoria (`configure_memory({chip, slow, fast})`) y se pasa a `eng::App`. En el contrato D no se instancia a mano: `eng::run_game`/`eng::run_stage_game` llaman a `eng::amiga::run_demo`, que construye la plataforma, el backend y el `App` con el host de juego.

## 2. Bootstrap y arranque

| Pieza | Fichero | Papel |
|---|---|---|
| `eng::amiga::run_demo` | [platform/amiga/entry.hpp](../../../../engine/include/eng/platform/amiga/entry.hpp) | Prepara memoria/display de Amiga, ejecuta el host con `VblankWait::Active` y publica el estado de arranque para el runner. |
| `AmigaBackend` | [platform/amiga/backend.hpp](../../../../engine/include/eng/platform/amiga/backend.hpp) | Implementa `configure_memory`, `memory_manager`, `effect_caps`, `game_assets`, `assets`, `audio`, `game_audio` y los servicios que el `App` sondea con `if constexpr`. |
| `platform/amiga/input_poll.hpp` | [input_poll.hpp](../../../../engine/include/eng/platform/amiga/input_poll.hpp) | Rellena el estado lógico de entrada por frame (joystick, ratón, teclado) sin que el juego sondee registros. |
| `HostBackend` | [game_api_runtime.hpp](../../../../engine/include/eng/api/game_api_runtime.hpp) `:307` | Sustituto de contrato: valida firmas, pila de escenas, capas y ciclo de vida en tests host. |

Requisitos de la plataforma que consume el `App`: memoria tipada y gestor de bancos; display y composición (planos, Copper, toma de pantalla); espera de VBlank por señal (`VblankWait::Active`); audio de juego (`AudioMode::Game`, `game_audio`); assets por manifiesto (`game_assets`) o registro legacy (`assets`); entrada por frame; y, si existe, overlay de host (`debug`). El `App` sondea cada capacidad con `requires` para no obligar a los backends de prueba a implementar lo que no usan.

## 3. Memoria y hardware en Amiga

- **Bancos:** el backend separa Chip (visible para Agnus y DMA), Slow (comparte bus DMA) y Fast (solo CPU). Los buffers que lee el hardware (bitplanes, Copper, sprites, muestras, mezclador) se reservan como `Block<Tag, MemoryKind::Chip>`/`ChipView<Tag>`; no se convierten en `Span` agnóstico. Ver [MEMORY_MODEL.md](../../../engine/architecture/MEMORY_MODEL.md) e [INTERNAL_TYPE_SYSTEM.md](../../../engine/architecture/INTERNAL_TYPE_SYSTEM.md).
- **Display:** `App::start()` compone la escena planar desde `GameDisplay` con `scene_resources` y `bus_budget_input`; `run_game`/`run_stage_game` fijan layout `Interleaved`. El modelo de Copper, doble buffer y registro único de configuración está en [DISPLAY_COMPOSITION.md](../../../engine/architecture/DISPLAY_COMPOSITION.md) y [COHERENCIA_DE_SETUP.md](../../../engine/architecture/COHERENCIA_DE_SETUP.md).
- **Tiempo y VBlank:** el bucle de juego duerme en `Wait()` sobre el latido del mini-SO; la IRQ de VBlank avanza el frame. La entrada se lee por frame y el audio de juego avanza en el VBlank. El reloj de microsegundos usa CIA-A Timer B ([MINI_OS_TIME.md](../../../engine/architecture/MINI_OS_TIME.md)); la espera por polling es solo fallback de validación.
- **Hardware directo:** `eng::hw`, `eng::cpu`, `eng::parallel` y los registros Amiga existen para demos de técnica y para el backend; quedan fuera del contrato D. El inventario y la política de ROM/kernel están en [HARDWARE_INVENTORY.md](../../../engine/architecture/HARDWARE_INVENTORY.md) y [HARDWARE_AND_ROM_KERNEL_POLICY.md](../../../engine/architecture/HARDWARE_AND_ROM_KERNEL_POLICY.md).

## 4. Frontera con el contrato D

| Regla | Consecuencia |
|---|---|
| El juego no incluye `backend.hpp` ni cabeceras de hardware | La lógica es portable y testeable en host; el backend solo aparece en `main()` de demos imperativas o dentro de `run_game`/`run_stage_game`. |
| El backend no expone registros ni punteros al juego | El juego usa tipos de dominio (`Screen`, `BackgroundLayer`, `Device` solo como escape avanzado) y el backend los materializa. |
| Los hosts son plantillas sobre el backend | No hay despacho virtual ni heap; el tipo concreto se elige en compilación (`ENG_AMIGA` o `HostBackend`). |
| El layout lo fija el arranque D | El juego D no elige `Contiguous`/`Interleaved`; lo hacen `run_game` y `run_stage_game` (`game_api_runtime.hpp:386`, `game_stage_runtime.hpp:576`). |
| La validación en Amiga es obligatoria | El host/contrato no sustituye a WinUAE, captura y visión; el procedimiento está en [PROCEDIMIENTO_DEMOS_Y_JUEGOS.md](../../../guides/methodology/PROCEDIMIENTO_DEMOS_Y_JUEGOS.md). |

## 5. Cómo añadir o cambiar un backend

1. Implementar el conjunto que el `App` sondea: memoria (`memory_manager`, `configure_memory`), display/composición y toma de pantalla, VBlank, entrada por frame, audio de juego y assets. Usar `HostBackend` como referencia mínima de contrato y `AmigaBackend` como referencia completa.
2. Declarar `EffectCaps` reales de la máquina (`palette_patch`, `palette_scanline`, `hardware_scroll`, `framebuffer`) en su `effect_caps.hpp`, para que `resolve_background_layer` elija una estrategia representable.
3. Implementar el host de escenario de la máquina si difiere del de Amiga: la parte común (resolución de estrategia, degradación, orden de capas, reglas de convivencia) ya vive en el contrato D y se prueba con mocks en host.
4. Añadir pruebas host de contrato y una sonda en el emulador o máquina real; no declarar validado un backend por compilar en host.

Ver [PLATFORM_LAYERS.md](../../../engine/architecture/PLATFORM_LAYERS.md), [display-hosts.md](../../../engine/architecture/display-hosts.md) y [GAME_API_V1_SPEC.md](../../../engine/architecture/GAME_API_V1_SPEC.md). Volver a [niveles de abstracción](README.md) o al [índice del manual](../README.md).
