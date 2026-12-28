#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(arkanoid_assets_levels_bank, "out/assets/700_arkanoid/bricks.bank.dat");
INCBIN(arkanoid_assets_levels_tiles, "out/assets/700_arkanoid/levels.map.dat");
INCBIN(arkanoid_assets_bricks, "out/assets/700_arkanoid/bricks.bob");
INCBIN(arkanoid_assets_paddle, "out/assets/700_arkanoid/paddle.bob");
INCBIN(arkanoid_assets_paddle_wide, "out/assets/700_arkanoid/paddle_wide.bob");
INCBIN(arkanoid_assets_ball, "out/assets/700_arkanoid/ball.bob");
INCBIN(arkanoid_assets_powerup, "out/assets/700_arkanoid/powerup.bob");
INCBIN(arkanoid_assets_logo, "out/assets/700_arkanoid/logo.bob");
INCBIN(arkanoid_assets_digits, "out/assets/700_arkanoid/digits.bob");
INCBIN(arkanoid_assets_hud_labels, "out/assets/700_arkanoid/hud_labels.bob");
INCBIN(arkanoid_assets_texts, "out/assets/700_arkanoid/texts.bob");
INCBIN(arkanoid_assets_theme, "out/assets/700_arkanoid/theme.mod");
INCBIN(arkanoid_assets_bounce, "out/assets/700_arkanoid/bounce.raw");
INCBIN(arkanoid_assets_brick, "out/assets/700_arkanoid/brick.raw");
INCBIN(arkanoid_assets_powerup_sfx, "out/assets/700_arkanoid/powerup.raw");
INCBIN(arkanoid_assets_gameover, "out/assets/700_arkanoid/gameover.raw");

namespace arkanoid_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define ARKANOID_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u16* levels_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_levels_bank); }
[[nodiscard]] inline eng::u32 levels_bank_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_levels_bank); }
[[nodiscard]] inline const eng::u16* levels_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_levels_tiles); }

[[nodiscard]] inline const eng::u8* bricks_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_bricks); }
[[nodiscard]] inline eng::u32 bricks_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_bricks); }
[[nodiscard]] inline eng::graphics::Bob bricks_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 16u;
	d.planes = 5u;
	d.frame_count = 16u;
	d.frame_stride = 640u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* paddle_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_paddle); }
[[nodiscard]] inline eng::u32 paddle_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_paddle); }
[[nodiscard]] inline eng::graphics::Bob paddle_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 64u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 640u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* paddle_wide_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_paddle_wide); }
[[nodiscard]] inline eng::u32 paddle_wide_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_paddle_wide); }
[[nodiscard]] inline eng::graphics::Bob paddle_wide_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 96u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 960u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* ball_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_ball); }
[[nodiscard]] inline eng::u32 ball_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_ball); }
[[nodiscard]] inline eng::graphics::Bob ball_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 16u;
	d.planes = 5u;
	d.frame_count = 3u;
	d.frame_stride = 640u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* powerup_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_powerup); }
[[nodiscard]] inline eng::u32 powerup_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_powerup); }
[[nodiscard]] inline eng::graphics::Bob powerup_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 16u;
	d.planes = 5u;
	d.frame_count = 2u;
	d.frame_stride = 640u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* logo_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_logo); }
[[nodiscard]] inline eng::u32 logo_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_logo); }
[[nodiscard]] inline eng::graphics::Bob logo_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 384u;
	d.height = 48u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 23040u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* digits_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_digits); }
[[nodiscard]] inline eng::u32 digits_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_digits); }
[[nodiscard]] inline eng::graphics::Bob digits_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 10u;
	d.frame_stride = 320u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* hud_labels_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_hud_labels); }
[[nodiscard]] inline eng::u32 hud_labels_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_hud_labels); }
[[nodiscard]] inline eng::graphics::Bob hud_labels_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 640u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 6400u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* texts_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_texts); }
[[nodiscard]] inline eng::u32 texts_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_texts); }
[[nodiscard]] inline eng::graphics::Bob texts_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 384u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 12u;
	d.frame_stride = 3840u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	d.pair_guarded = true;
	return d;
}

[[nodiscard]] inline const eng::u8* theme_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_theme); }
[[nodiscard]] inline eng::u32 theme_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_theme); }

[[nodiscard]] inline const eng::u8* bounce_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_bounce); }
[[nodiscard]] inline eng::u32 bounce_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_bounce); }

[[nodiscard]] inline const eng::u8* brick_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_brick); }
[[nodiscard]] inline eng::u32 brick_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_brick); }

[[nodiscard]] inline const eng::u8* powerup_sfx_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_powerup_sfx); }
[[nodiscard]] inline eng::u32 powerup_sfx_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_powerup_sfx); }

[[nodiscard]] inline const eng::u8* gameover_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_gameover); }
[[nodiscard]] inline eng::u32 gameover_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_gameover); }

/// Registra **todos** los assets del manifiesto en el `Assets` del juego, con su geometría.
/// `Assets` es plantilla para no acoplar el header a `eng/api/assets.hpp` (lo incluye el juego).
template <class Assets>
[[nodiscard]] inline bool register_assets(Assets& a) noexcept {
	if (!a.add_tilemap("levels", levels_bank_words(), levels_bank_size() / 2u, 80u, levels_tiles_words(), 18u, 30u)) return false;
	if (!a.add_sprite("bricks", bricks_data(), bricks_size(), bricks_desc())) return false;
	if (!a.add_sprite("paddle", paddle_data(), paddle_size(), paddle_desc())) return false;
	if (!a.add_sprite("paddle_wide", paddle_wide_data(), paddle_wide_size(), paddle_wide_desc())) return false;
	if (!a.add_sprite("ball", ball_data(), ball_size(), ball_desc())) return false;
	if (!a.add_sprite("powerup", powerup_data(), powerup_size(), powerup_desc())) return false;
	if (!a.add_sprite("logo", logo_data(), logo_size(), logo_desc())) return false;
	if (!a.add_sprite("digits", digits_data(), digits_size(), digits_desc())) return false;
	if (!a.add_sprite("hud_labels", hud_labels_data(), hud_labels_size(), hud_labels_desc())) return false;
	if (!a.add_sprite("texts", texts_data(), texts_size(), texts_desc())) return false;
	if (!a.template add<eng::MusicTag>("theme", theme_data(), theme_size())) return false;
	if (!a.add_sample("bounce", bounce_data(), bounce_size())) return false;
	if (!a.add_sample("brick", brick_data(), brick_size())) return false;
	if (!a.add_sample("powerup_sfx", powerup_sfx_data(), powerup_sfx_size())) return false;
	if (!a.add_sample("gameover", gameover_data(), gameover_size())) return false;
	return true;
}

#undef ARKANOID_ASSETS_BLOB_SIZE

} // namespace arkanoid_assets
