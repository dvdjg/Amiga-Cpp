#pragma once

/// \file render.hpp
/// **Fachada de render**: display, pantalla, framebuffer, plan de Blitter, composición, paleta,
/// efectos y superficies de dibujo. `api.hpp` la reúne con el resto de fachadas; un demo que
/// solo dibuja puede incluir esta cabecera y el contrato de `App` que necesite.
///
/// No define tipos nuevos: reexporta las fuentes canónicas.

#include <eng/api/display.hpp>
#include <eng/api/effects.hpp>
#include <eng/api/framebuffer.hpp>
#include <eng/api/screen.hpp>
#include <eng/field/draw_target.hpp>
#include <eng/field/raster.hpp>
#include <eng/field/strip_scroller.hpp>
#include <eng/field/surface.hpp>
#include <eng/graphics/anim.hpp>
#include <eng/graphics/blitter_state.hpp>
#include <eng/graphics/composition/compose.hpp>
#include <eng/graphics/font8.hpp>
#include <eng/graphics/font_italic.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/glyph_cache.hpp>
#include <eng/graphics/map_sprite.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/graphics/palette32.hpp>
#include <eng/graphics/sprite_asset.hpp>
