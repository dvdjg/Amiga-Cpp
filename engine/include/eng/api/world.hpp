#pragma once

/// \file world.hpp
/// **Fachada de mundo y escena**: vocabulario de escena/scroll/tiles, `DpfWorld`, capas,
/// actores, sprites y los motores de mundo. `api.hpp` la reúne con el resto de fachadas.
///
/// No define tipos nuevos: reexporta las fuentes canónicas. El backend se sigue instanciando
/// en `main()`; esta fachada no lo incluye.

#include <eng/graphics/sprite_writer.hpp>
#include <eng/api/scene.hpp>
#include <eng/api/scroll.hpp>
#include <eng/core/util/action_buffer.hpp>
#include <eng/core/util/frame_timer.hpp>
#include <eng/api/tiled.hpp>
#include <eng/api/tilemap_file.hpp>
#include <eng/api/level_file.hpp>
#include <eng/api/world_render.hpp>
#include <eng/field/level_presenter.hpp>
#include <eng/field/scroll_stage.hpp>
#include <eng/field/tile_box_query.hpp>
#include <eng/field/tile_nav.hpp>
#include <eng/level.hpp>
#include <eng/map/shadow_layer.hpp>
#include <eng/map/static_object_layer.hpp>
#include <eng/map/tile_flags.hpp>
#include <eng/scene/actor.hpp>
#include <eng/scene/dpf_world.hpp>
#include <eng/scene/entity_pool.hpp>
#include <eng/scene/formation.hpp>
#include <eng/scene/layer.hpp>
#include <eng/scene/kinematic.hpp>
#include <eng/scene/mechanisms.hpp>
#include <eng/scene/moving_platform.hpp>
#include <eng/scene/player_state.hpp>
#include <eng/scene/projectile_pool.hpp>
#include <eng/scene/shot_pattern.hpp>
#include <eng/scene/shooter_session.hpp>
#include <eng/scene/wave_director.hpp>
#include <eng/scene/sprite_bank.hpp>
#include <eng/scene/sprite_director.hpp>
#include <eng/scene/sprite_pass.hpp>
#include <eng/scene/trajectory.hpp>
#include <eng/scene/virtual_scene.hpp>
#include <eng/scene/world.hpp>
