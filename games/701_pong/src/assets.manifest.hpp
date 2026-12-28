#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(pong_assets_bg, "out/assets/701_pong/bg.bpl");
INCBIN(pong_assets_ball, "out/assets/701_pong/ball.bob");
INCBIN(pong_assets_paddle_cyan, "out/assets/701_pong/paddle_cyan.bob");
INCBIN(pong_assets_paddle_orange, "out/assets/701_pong/paddle_orange.bob");
INCBIN(pong_assets_lives, "out/assets/701_pong/lives.bob");
INCBIN(pong_assets_bolt, "out/assets/701_pong/bolt.bob");

namespace pong_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define PONG_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u8* bg_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_bg); }
[[nodiscard]] inline eng::u32 bg_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_bg); }

[[nodiscard]] inline const eng::u8* ball_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_ball); }
[[nodiscard]] inline eng::u32 ball_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_ball); }
[[nodiscard]] inline eng::graphics::Bob ball_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 8u;
	d.planes = 4u;
	d.frame_count = 4u;
	d.frame_stride = 256u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* paddle_cyan_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_paddle_cyan); }
[[nodiscard]] inline eng::u32 paddle_cyan_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_paddle_cyan); }
[[nodiscard]] inline eng::graphics::Bob paddle_cyan_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 24u;
	d.planes = 4u;
	d.frame_count = 2u;
	d.frame_stride = 768u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* paddle_orange_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_paddle_orange); }
[[nodiscard]] inline eng::u32 paddle_orange_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_paddle_orange); }
[[nodiscard]] inline eng::graphics::Bob paddle_orange_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 24u;
	d.planes = 4u;
	d.frame_count = 2u;
	d.frame_stride = 768u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* lives_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_lives); }
[[nodiscard]] inline eng::u32 lives_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_lives); }
[[nodiscard]] inline eng::graphics::Bob lives_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 96u;
	d.height = 8u;
	d.planes = 4u;
	d.frame_count = 4u;
	d.frame_stride = 768u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* bolt_data() noexcept { return reinterpret_cast<const eng::u8*>(pong_assets_bolt); }
[[nodiscard]] inline eng::u32 bolt_size() noexcept { return PONG_ASSETS_BLOB_SIZE(pong_assets_bolt); }
[[nodiscard]] inline eng::graphics::Bob bolt_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 4u;
	d.planes = 4u;
	d.frame_count = 2u;
	d.frame_stride = 128u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_bitmap("bg", bg_data(), bg_size(), 320u, 256u, 4u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_sprite("ball", ball_data(), ball_size(), ball_desc())) return false;
	if (!a.add_sprite("paddle_cyan", paddle_cyan_data(), paddle_cyan_size(), paddle_cyan_desc())) return false;
	if (!a.add_sprite("paddle_orange", paddle_orange_data(), paddle_orange_size(), paddle_orange_desc())) return false;
	if (!a.add_sprite("lives", lives_data(), lives_size(), lives_desc())) return false;
	if (!a.add_sprite("bolt", bolt_data(), bolt_size(), bolt_desc())) return false;
	return true;
}

#undef PONG_ASSETS_BLOB_SIZE

} // namespace pong_assets
