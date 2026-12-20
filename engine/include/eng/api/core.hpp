#pragma once

/// \file core.hpp
/// **Fachada base** para juegos y demos: tipos, memoria, presupuesto de recursos y utilidades
/// de secuencia/expected que no dependen del display ni de una escena concreta.
///
/// Úsala cuando el consumidor no necesite `App`/`Screen`/`DpfWorld`; `api.hpp` la reúne con el
/// resto de fachadas. No define tipos nuevos: reexporta las fuentes canónicas.

#include <eng/core/types/box.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/action_buffer.hpp>
#include <eng/core/util/expected.hpp>
#include <eng/core/util/frame_timer.hpp>
#include <eng/core/util/sequence.hpp>
#include <eng/memory/arena.hpp>
#include <eng/memory/memory_manager.hpp>
#include <eng/res/budget.hpp>
#include <eng/res/file_buffer.hpp>
#include <eng/res/palette_file.hpp>
#include <eng/res/load.hpp>
