# HOST-543 - platform_effect_caps

Test host de los **perfiles portables de efectos por máquina** (F8 del `ROADMAP_DISPLAY_PORTABLE`): Atari ST, Mega Drive y Neo Geo declaran `EffectCaps` y resuelven la misma intención `BackgroundLayer` que un juego Amiga, sin cambiar el juego.

## Qué valida

- **Atari ST** (`eng/platform/atari_st/effect_caps.hpp`): paleta por frame exacta, sin paleta por línea (Copper ausente → aproximada por bandas), scroll Shifter hardware y framebuffer. `1:1` → `HardwareFineScroll`; parallax → `CpuBlit` aproximado.
- **Mega Drive** (`eng/platform/megadrive/effect_caps.hpp`): paleta por línea exacta (CRAM/HBlank), scroll VDP y **sin framebuffer**. Con plano B libre → `SplitPlayfield`; sin plano libre `1:1` → `HardwareFineScroll`; parallax sin plano → `None` (no se finge `CpuBlit`).
- **Neo Geo** (`eng/platform/neogeo/effect_caps.hpp`): paleta por línea y scroll LSPC, **sin framebuffer**; fix layer como capa propia (`SplitPlayfield`); sin layer libre `1:1` → `HardwareFineScroll`; parallax → `None`.
- **Resolvedor compartido**: `resolve_effect_support` y `resolve_background_layer` del contrato D eligen la estrategia portable en las tres máquinas; una capa inválida da `None`.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/543_platform_effect_caps
```

## Referencia

`docs/engine/architecture/display-hosts.md` (tabla de capacidades por máquina) y `docs/guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md` (F8).
