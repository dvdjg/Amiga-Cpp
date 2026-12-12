#pragma once

/// \file debug.hpp
/// **Fachada de diagnóstico**: run-status del runner, HUD de host, contadores, telemetría y
/// profiling. Un juego normal no la necesita; las demos y el runner la usan para publicar su
/// estado.
///
/// No define tipos nuevos: reexporta las fuentes canónicas.

#include <eng/debug/host_hud.hpp>
#include <eng/debug/hud.hpp>
#include <eng/debug/metrics.hpp>
#include <eng/debug/peripheral.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/run_status.hpp>
