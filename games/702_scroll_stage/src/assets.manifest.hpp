#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(scroll_stage_assets_bg, "out/assets/702_scroll_stage/bg.bpl");

namespace scroll_stage_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define SCROLL_STAGE_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u8* bg_data() noexcept { return reinterpret_cast<const eng::u8*>(scroll_stage_assets_bg); }
[[nodiscard]] inline eng::u32 bg_size() noexcept { return SCROLL_STAGE_ASSETS_BLOB_SIZE(scroll_stage_assets_bg); }

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_bitmap("bg", bg_data(), bg_size(), 640u, 256u, 3u, eng::graphics::PlaneLayout::Interleaved)) return false;
	return true;
}

#undef SCROLL_STAGE_ASSETS_BLOB_SIZE

} // namespace scroll_stage_assets
