# HOST-542 - scroll_stage_host

Test host del **host D de escenario** (`eng::detail::ScrollStageHost` + `eng::run_stage_game`) de la fase F1 del `ROADMAP_DISPLAY_PORTABLE`.

## Qué valida

- **`run_stage_game(game, display)` en host/contrato**: conduce `init` una vez y `update`/`render` por frame con el `HostBackend`; si el juego llama `app.request_stop()` el bucle se detiene tras ese frame, `stop_requested()` lo confirma y la llamada devuelve 0.
- **`StageApp`**: expone `surface()`, `add_background_layer()`, `input()`, `assets()`, `save()`, `request_stop()`, `stop_requested()`, `effect_caps()`, `play_music`/`stop_music`; **no** expone `screen()` ni `present()` (no se mezcla el sustrato planar con el escenario). `ScrollStageHost::prestart` reenvía `prestart(auto& app)` al juego antes del takeover para leer `app.save()` con DOS vivo; `run_stage_game` en host también llama `prestart`.
- **Capa y estrategia**: una `BackgroundLayer` válida con bitmap en Chip se registra; con `EffectCaps` simuladas (`framebuffer=true`, `hardware_scroll=false`) se resuelve como `CpuBlit`; `surface()` refleja ventana, planos y `camera_x = scroll_x`.
- **Copia CPU del host (fallback CpuBlit)**: el framebuffer simulado contiene la ventana visible de la capa desplazada por `scroll_x` (comprobación bit a bit contra el patrón de origen).
- **Orden de capas**: con dos capas registradas en orden frontal→fondo, el host las pinta por `depth` ascendente y el framebuffer final es la capa frontal desplazada por su propio `scroll_x`.
- **Juego solo-`init`**: el host no exige `update`/`render`.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/ui/542_scroll_stage_host
```

## Referencia

`docs/engine/architecture/display-hosts.md`, `engine/include/eng/api/game_stage_runtime.hpp` y `docs/guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md` (F1).
