#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(asset_scroll_terrain_bank, "demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets/atlas_bank.dat");
INCBIN(asset_scroll_terrain_tiles, "demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets/atlas_tiles.dat");
INCBIN(asset_scroll_pal, "demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets/atlas_palette.dat");

namespace asset_scroll {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define ASSET_SCROLL_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u16* terrain_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(asset_scroll_terrain_bank); }
[[nodiscard]] inline eng::u32 terrain_bank_size() noexcept { return ASSET_SCROLL_BLOB_SIZE(asset_scroll_terrain_bank); }
[[nodiscard]] inline const eng::u16* terrain_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(asset_scroll_terrain_tiles); }

[[nodiscard]] inline const eng::u16* pal_words() noexcept { return reinterpret_cast<const eng::u16*>(asset_scroll_pal); }
[[nodiscard]] inline eng::u32 pal_size() noexcept { return ASSET_SCROLL_BLOB_SIZE(asset_scroll_pal); }

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_tilemap("terrain", terrain_bank_words(), terrain_bank_size() / 2u, 48u, terrain_tiles_words(), 256u, 32u)) return false;
	if (!a.template add<eng::PaletteTag>("pal", reinterpret_cast<const eng::u8*>(pal_words()), pal_size())) return false;
	return true;
}

#undef ASSET_SCROLL_BLOB_SIZE

} // namespace asset_scroll
