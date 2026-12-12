#pragma once

/// \file ui.hpp
/// **Fachada de interfaz**: HUD de juego, GUI y puntero por hardware. `api.hpp` la reúne con
/// el resto de fachadas; un juego sin UI puede omitirla para no cargar sus dependencias.
///
/// No define tipos nuevos: reexporta las fuentes canónicas.

#include <eng/hud/hud.hpp>
#include <eng/ui/pointer.hpp>
#include <eng/ui/ui.hpp>
