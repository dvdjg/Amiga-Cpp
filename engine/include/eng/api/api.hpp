#pragma once

/// \file api.hpp
/// **Paraguas de compatibilidad** de las fachadas temáticas: `core`, `game`, `render`, `world`, `ui` y `debug`. Para compilaciones ligeras, incluye solo la fachada que corresponda al contrato que uses (`api/world.hpp` para `DpfWorld`, etc.); este paraguas reúne todas. `audio` no entra aquí a propósito: incluye el reproductor de módulos Amiga (ver `api/audio.hpp`).
/// **Fachada pública del engine**: un solo `#include` para el código de juego/demo.
///
/// Reúne las cabeceras **estables** de la API —bucle y contrato de juego, escena y
/// composición, dibujo (`Surface`/`DrawTarget`/`FramePlan`), rasterizado CPU/Blitter,
/// paleta, entrada, tareas de fondo, los valores preparados de Blitter, la librería GUI
/// (`eng::ui`) y el HUD de juego (`eng::hud`)— sin definir tipos nuevos: solo incluye las
/// fuentes canónicas, de modo que no hay duplicación ni una segunda verdad que mantener.
///
/// **No incluye el backend** (p. ej. `eng/platform/amiga/backend.hpp`): el backend se
/// instancia en `main()` y se pasa a `eng::Engine`. Un juego portable incluye solo esta
/// fachada; una demo Amiga añade su backend y (si procede) las utilidades de plataforma.
///
/// Ver `docs/engine/architecture/ENGINE_STRUCTURE_REVIEW.md` para el estado de la
/// consolidación de la API pública.

#include <eng/api/budget.hpp>
#include <eng/api/core.hpp>
#include <eng/api/game.hpp>
#include <eng/api/render.hpp>
#include <eng/api/world.hpp>
#include <eng/api/ui.hpp>
#include <eng/api/debug.hpp>
