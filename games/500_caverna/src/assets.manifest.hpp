#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(caverna_assets_cave_bank, "games/500_caverna/assets/cave_bank.dat");
INCBIN(caverna_assets_cave_tiles, "games/500_caverna/assets/cave_tiles.dat");
INCBIN(caverna_assets_terrain_bank, "games/500_caverna/assets/terrain_bank.dat");
INCBIN(caverna_assets_terrain_tiles, "games/500_caverna/assets/terrain_tiles.dat");
INCBIN(caverna_assets_pal, "games/500_caverna/assets/caverna_palette.dat");
INCBIN(caverna_assets_theme, "assets/amiga/audio/testmod.p61");
INCBIN(caverna_assets_jump, "games/500_caverna/assets/jump.raw");
INCBIN(caverna_assets_shot, "games/500_caverna/assets/shot.raw");
INCBIN(caverna_assets_hit, "games/500_caverna/assets/hit.raw");

namespace caverna_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define CAVERNA_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u16* cave_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_assets_cave_bank); }
[[nodiscard]] inline eng::u32 cave_bank_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_cave_bank); }
[[nodiscard]] inline const eng::u16* cave_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_assets_cave_tiles); }

[[nodiscard]] inline const eng::u16* terrain_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_assets_terrain_bank); }
[[nodiscard]] inline eng::u32 terrain_bank_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_terrain_bank); }
[[nodiscard]] inline const eng::u16* terrain_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_assets_terrain_tiles); }

[[nodiscard]] inline const eng::u16* pal_words() noexcept { return reinterpret_cast<const eng::u16*>(caverna_assets_pal); }
[[nodiscard]] inline eng::u32 pal_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_pal); }

[[nodiscard]] inline const eng::u8* theme_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_assets_theme); }
[[nodiscard]] inline eng::u32 theme_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_theme); }

[[nodiscard]] inline const eng::u8* jump_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_assets_jump); }
[[nodiscard]] inline eng::u32 jump_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_jump); }

[[nodiscard]] inline const eng::u8* shot_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_assets_shot); }
[[nodiscard]] inline eng::u32 shot_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_shot); }

[[nodiscard]] inline const eng::u8* hit_data() noexcept { return reinterpret_cast<const eng::u8*>(caverna_assets_hit); }
[[nodiscard]] inline eng::u32 hit_size() noexcept { return CAVERNA_ASSETS_BLOB_SIZE(caverna_assets_hit); }

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_tilemap("cave", cave_bank_words(), cave_bank_size() / 2u, 48u, cave_tiles_words(), 256u, 32u)) return false;
	if (!a.add_tilemap("terrain", terrain_bank_words(), terrain_bank_size() / 2u, 48u, terrain_tiles_words(), 256u, 32u)) return false;
	if (!a.template add<eng::PaletteTag>("pal", reinterpret_cast<const eng::u8*>(pal_words()), pal_size())) return false;
	if (!a.template add<eng::MusicTag>("theme", theme_data(), theme_size())) return false;
	if (!a.add_sample("jump", jump_data(), jump_size())) return false;
	if (!a.add_sample("shot", shot_data(), shot_size())) return false;
	if (!a.add_sample("hit", hit_data(), hit_size())) return false;
	return true;
}

#undef CAVERNA_ASSETS_BLOB_SIZE

} // namespace caverna_assets
