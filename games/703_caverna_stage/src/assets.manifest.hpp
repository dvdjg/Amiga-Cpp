#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(caverna_stage_assets_cave_bank, "games/500_caverna/assets/cave_bank.dat");
INCBIN(caverna_stage_assets_cave_tiles, "games/500_caverna/assets/cave_tiles.dat");
INCBIN(caverna_stage_assets_terrain_bank, "games/500_caverna/assets/terrain_bank.dat");
INCBIN(caverna_stage_assets_terrain_tiles, "games/500_caverna/assets/terrain_tiles.dat");
INCBIN(caverna_stage_assets_pal, "games/500_caverna/assets/caverna_palette.dat");
INCBIN(caverna_stage_assets_player, "games/703_caverna_stage/assets/player.bpl");
INCBIN(caverna_stage_assets_enemy1, "games/703_caverna_stage/assets/enemy1.bpl");
INCBIN(caverna_stage_assets_enemy2, "games/703_caverna_stage/assets/enemy2.bpl");
INCBIN(caverna_stage_assets_enemy3, "games/703_caverna_stage/assets/enemy3.bpl");
INCBIN(caverna_stage_assets_bullet, "games/703_caverna_stage/assets/bullet.bpl");

namespace caverna_stage_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define CAVERNA_STAGE_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u16* cave_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_stage_assets_cave_bank); }
[[nodiscard]] inline eng::u32 cave_bank_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_cave_bank); }
[[nodiscard]] inline const eng::u16* cave_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_stage_assets_cave_tiles); }

[[nodiscard]] inline const eng::u16* terrain_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_stage_assets_terrain_bank); }
[[nodiscard]] inline eng::u32 terrain_bank_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_terrain_bank); }
[[nodiscard]] inline const eng::u16* terrain_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_stage_assets_terrain_tiles); }

[[nodiscard]] inline const eng::u16* pal_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_stage_assets_pal); }
[[nodiscard]] inline eng::u32 pal_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_pal); }

[[nodiscard]] inline const eng::u8* player_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_stage_assets_player); }
[[nodiscard]] inline eng::u32 player_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_player); }

[[nodiscard]] inline const eng::u8* enemy1_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_stage_assets_enemy1); }
[[nodiscard]] inline eng::u32 enemy1_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_enemy1); }

[[nodiscard]] inline const eng::u8* enemy2_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_stage_assets_enemy2); }
[[nodiscard]] inline eng::u32 enemy2_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_enemy2); }

[[nodiscard]] inline const eng::u8* enemy3_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_stage_assets_enemy3); }
[[nodiscard]] inline eng::u32 enemy3_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_enemy3); }

[[nodiscard]] inline const eng::u8* bullet_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_stage_assets_bullet); }
[[nodiscard]] inline eng::u32 bullet_size() noexcept { return CAVERNA_STAGE_ASSETS_BLOB_SIZE(caverna_stage_assets_bullet); }

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_tilemap("cave", cave_bank_words(), cave_bank_size() / 2u, 48u, cave_tiles_words(), 256u, 32u)) return false;
	if (!a.add_tilemap("terrain", terrain_bank_words(), terrain_bank_size() / 2u, 48u, terrain_tiles_words(), 256u, 32u)) return false;
	if (!a.template add<eng::PaletteTag>("pal", reinterpret_cast<const eng::u8*>(pal_words()), pal_size())) return false;
	if (!a.add_bitmap("player", player_data(), player_size(), 16u, 16u, 2u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_bitmap("enemy1", enemy1_data(), enemy1_size(), 16u, 16u, 2u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_bitmap("enemy2", enemy2_data(), enemy2_size(), 16u, 16u, 2u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_bitmap("enemy3", enemy3_data(), enemy3_size(), 16u, 16u, 2u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_bitmap("bullet", bullet_data(), bullet_size(), 16u, 16u, 2u, eng::graphics::PlaneLayout::Interleaved)) return false;
	return true;
}

#undef CAVERNA_STAGE_ASSETS_BLOB_SIZE

} // namespace caverna_stage_assets
