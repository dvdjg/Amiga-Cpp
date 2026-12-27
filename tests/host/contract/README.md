# Tests HOST — contract

Categoría `contract` de la batería host (L1), dedicada a los gates de calidad del contrato API v1 (H2). El índice de categorías está en [../README.md](../README.md) y la taxonomía en [docs/testing/TAXONOMY.md](../../../docs/testing/TAXONOMY.md).

## Catálogo

| ID | Test | Qué cubre |
|----|------|-----------|
| HOST-540 | [api_v1_contract_gates](540_api_v1_contract_gates/README.md) | Clasificador fps estable compartido (`games/700_arkanoid/analyze-lib.mjs`) con fixtures PASS/FAIL (mediana, ventanas, dispersión, cuantización); autotest del runner de contrato con fixture simulado; e invocación de `tools/check/api-contract.*` sobre `games/700_arkanoid/src` y compilación de `tests/contract/api_v1` cuando existen (si faltan, SKIP con dependencia H0/H1). |
| HOST-541 | [stage_contract](541_stage_contract/README.md) | Contrato D de escenario (F0 de `ROADMAP_DISPLAY_PORTABLE`): firmas de `StageSurface` y `run_stage_game(game, display)` por compilación (sin host), convivencia con `run_game`, separación de `Screen` y resolvedor `BackgroundLayer` constante con capa inválida → `None`. |
| HOST-543 | [platform_effect_caps](543_platform_effect_caps/README.md) | Perfiles portables de efectos (F8): `EffectCaps` y `resolve_background_layer` de Atari ST, Mega Drive y Neo Geo (paleta por frame/línea, scroll hardware, sin framebuffer en MD/Neo Geo, `SplitPlayfield`/`HardwareFineScroll`/`CpuBlit`/`None`). |
| HOST-554 | [input_audio_api](554_input_audio_api/README.md) | Flancos de entrada D (`Input::begin_frame`, `pad*_pressed/released`, ratón, `key_pressed`, `any_pressed`), teclas comunes `eng::Key` (AHRM), `SfxOptions`, `music_playing()` y volúmenes 0..64. |

## Dependencias de otros hilos

- H0: `tools/check/api-contract.{mjs,sh}`, `engine/include/eng/api/game_api.hpp` y `tests/contract/api_v1/**`.
- H1: `games/700_arkanoid/src/**`.
- Mientras esas rutas no existan, el test HOST-540 pasa sus fixtures propios y reporta `SKIP` explícito con la dependencia; al aparecer se ejecutan sin cambios.
