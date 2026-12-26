# HOST-541 - stage_contract

Test host del **contrato D de escenario** (fase F0 del `ROADMAP_DISPLAY_PORTABLE`): fija por compilación las firmas mínimas de `StageSurface` y `run_stage_game` sin implementar todavía el host (`ScrollStageHost`, F1).

## Qué valida

- **`StageSurface` como tipo de valor**: ventana visible (`width`/`height`), cámara (`camera_x`/`camera_y`) y planos; `valid()` exige ancho múltiplo de 16, alto positivo y al menos un plano (misma alineación que `BackgroundLayer`).
- **`run_stage_game(game, display)`**: existe con la firma `int(Game&, const GameDisplay&)`, paralela a `run_game`; los dos arranques D conviven.
- **Separación de sustratos**: `StageSurface` no es un alias de `Screen` (el juego planar sigue con `run_game`/`Screen`; el de escenario declara `StageSurface`/`BackgroundLayer`).
- **Resolvedor portable sin backend**: `resolve_background_layer` sigue siendo `constexpr` y devuelve `None` para una capa sin bitmap válido aunque el frontend declare scroll hardware y framebuffer.

No llama a `run_stage_game` (la declaración de F0 no tiene definición hasta F1): el gate es de compilación de firmas.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/541_stage_contract
```

## Referencia

`docs/engine/architecture/display-hosts.md` (costuras reales de `App` y motores, contrato de escenario y reglas de convivencia) y `docs/guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md`.
