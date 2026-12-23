# HOST-539 · planner de escena para tilemap (`apply_scene_plan`)

Verifica `eng::scene::apply_scene_plan` (`engine/include/eng/scene/dpf_plan.hpp`), la elección de estrategia del §7 de `ROADMAP_GAME_API.md`:

- Un `ScenePlan` con una capa `Background` a banda completa elige `Single`: siembra viewport, tiles, planos, altura de display y paleta en `XlimitedSceneConfigT` y apaga `dpf.enabled`.
- `Background` + `Foreground` a banda completa (FG en PF2) elige `Dpf` y activa `dpf.enabled`/`foreground_is_pf2`.
- `Bands`, `Unsupported` y `Empty` se rechazan sin modificar la config (escape a `eng::playfield`).

`TilemapWorld` y `BitmapStage` (fachadas `eng::TilemapWorld`/`eng::BitmapStage`) consumen este planner; los consumidores son `500_caverna` (Dpf) y `227_platform_nav_level` (Single bitmap).

Ejecución:

```bash
bash tools/run-host-tests.sh tests/host/scene/539_level_planner
```
