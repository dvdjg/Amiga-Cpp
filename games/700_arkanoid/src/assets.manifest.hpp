#pragma once

/// \file assets.manifest.hpp
/// **GENERADO** por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json`. NO EDITAR A
/// MANO: cambia el JSON y regenera (`node tools/assets/gen-manifest.mjs <json>`). Declara los
/// `INCBIN` de los blobs y expone un accesor por asset más `register_assets(Assets&)`, que
/// registra cada recurso con su **geometría** (incrustada aquí, no en el código de juego).

#include "support/gcc8_c_support.h"

#include <eng/core/types/types.hpp>
#include <eng/graphics/sprite_asset.hpp>

INCBIN(arkanoid_assets_level1_bank, "out/assets/700_arkanoid/bricks.bank.dat");
INCBIN(arkanoid_assets_level1_tiles, "out/assets/700_arkanoid/bricks_l1.map.dat");
INCBIN(arkanoid_assets_level2_bank, "out/assets/700_arkanoid/bricks.bank.dat");
INCBIN(arkanoid_assets_level2_tiles, "out/assets/700_arkanoid/bricks_l2.map.dat");
INCBIN(arkanoid_assets_level3_bank, "out/assets/700_arkanoid/bricks.bank.dat");
INCBIN(arkanoid_assets_level3_tiles, "out/assets/700_arkanoid/bricks_l3.map.dat");
INCBIN(arkanoid_assets_pal, "out/assets/700_arkanoid/arkanoid.pal");
INCBIN(arkanoid_assets_title_logo, "out/assets/700_arkanoid/title_logo.bpl");
INCBIN(arkanoid_assets_paddle, "out/assets/700_arkanoid/paddle.bob");
INCBIN(arkanoid_assets_paddle_wide, "out/assets/700_arkanoid/paddle_wide.bob");
INCBIN(arkanoid_assets_ball, "out/assets/700_arkanoid/ball.bob");
INCBIN(arkanoid_assets_powerup, "out/assets/700_arkanoid/powerup.bob");
INCBIN(arkanoid_assets_theme, "assets/amiga/audio/testmod.p61");
INCBIN(arkanoid_assets_bounce, "out/assets/700_arkanoid/bounce.raw");
INCBIN(arkanoid_assets_brick, "out/assets/700_arkanoid/brick.raw");
INCBIN(arkanoid_assets_powerup_sfx, "out/assets/700_arkanoid/powerup.raw");
INCBIN(arkanoid_assets_gameover, "out/assets/700_arkanoid/gameover.raw");

namespace arkanoid_assets {

/// Tamaño del blob `sym` (diferencia de los símbolos `incbin_*_start`/`_end` de `INCBIN`).
#define ARKANOID_ASSETS_BLOB_SIZE(sym)                                                                          \
	static_cast<eng::u32>(reinterpret_cast<const char*>(&incbin_##sym##_end) -             \
			      incbin_##sym##_start)

[[nodiscard]] inline const eng::u16* level1_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level1_bank); }
[[nodiscard]] inline eng::u32 level1_bank_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_level1_bank); }
[[nodiscard]] inline const eng::u16* level1_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level1_tiles); }

[[nodiscard]] inline const eng::u16* level2_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level2_bank); }
[[nodiscard]] inline eng::u32 level2_bank_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_level2_bank); }
[[nodiscard]] inline const eng::u16* level2_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level2_tiles); }

[[nodiscard]] inline const eng::u16* level3_bank_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level3_bank); }
[[nodiscard]] inline eng::u32 level3_bank_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_level3_bank); }
[[nodiscard]] inline const eng::u16* level3_tiles_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_level3_tiles); }

[[nodiscard]] inline const eng::u16* pal_words() noexcept { return reinterpret_cast<const eng::u16*>(arkanoid_assets_pal); }
[[nodiscard]] inline eng::u32 pal_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_pal); }

[[nodiscard]] inline const eng::u8* title_logo_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_title_logo); }
[[nodiscard]] inline eng::u32 title_logo_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_title_logo); }

[[nodiscard]] inline const eng::u8* paddle_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_paddle); }
[[nodiscard]] inline eng::u32 paddle_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_paddle); }
[[nodiscard]] inline eng::graphics::Bob paddle_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 320u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	return d;
}

[[nodiscard]] inline const eng::u8* paddle_wide_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_paddle_wide); }
[[nodiscard]] inline eng::u32 paddle_wide_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_paddle_wide); }
[[nodiscard]] inline eng::graphics::Bob paddle_wide_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 48u;
	d.height = 8u;
	d.planes = 5u;
	d.frame_count = 1u;
	d.frame_stride = 480u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
	return d;
}

[[nodiscard]] inline const eng::u8* ball_data() noexcept { return reinterpret_cast<const eng::u8*>(arkanoid_assets_ball); }
[[nodiscard]] inline eng::u32 ball_size() noexcept { return ARKANOID_ASSETS_BLOB_SIZE(arkanoid_assets_ball); }
[[nodiscard]] inline eng::graphics::Bob ball_desc() noexcept {
	eng::graphics::Bob d {};
	d.width = 32u;
	d.height = 16u;
	d.planes = 5u;
	d.frame_count = 2u;
	d.frame_stride = 640u;
	d.layout = eng::graphics::BobLayout::Interleaved;
	d.draw = eng::graphics::BobDraw::CookieCut;
	d.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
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
	if (!a.add_tilemap("level1", level1_bank_words(), level1_bank_size() / 2u, 80u, level1_tiles_words(), 18u, 10u)) return false;
	if (!a.add_tilemap("level2", level2_bank_words(), level2_bank_size() / 2u, 80u, level2_tiles_words(), 18u, 10u)) return false;
	if (!a.add_tilemap("level3", level3_bank_words(), level3_bank_size() / 2u, 80u, level3_tiles_words(), 18u, 10u)) return false;
	if (!a.template add<eng::PaletteTag>("pal", reinterpret_cast<const eng::u8*>(pal_words()), pal_size())) return false;
	if (!a.add_bitmap("title_logo", title_logo_data(), title_logo_size(), 320u, 64u, 5u, eng::graphics::PlaneLayout::Interleaved)) return false;
	if (!a.add_sprite("paddle", paddle_data(), paddle_size(), paddle_desc())) return false;
	if (!a.add_sprite("paddle_wide", paddle_wide_data(), paddle_wide_size(), paddle_wide_desc())) return false;
	if (!a.add_sprite("ball", ball_data(), ball_size(), ball_desc())) return false;
	if (!a.add_sprite("powerup", powerup_data(), powerup_size(), powerup_desc())) return false;
	if (!a.template add<eng::MusicTag>("theme", theme_data(), theme_size())) return false;
	if (!a.add_sample("bounce", bounce_data(), bounce_size())) return false;
	if (!a.add_sample("brick", brick_data(), brick_size())) return false;
	if (!a.add_sample("powerup_sfx", powerup_sfx_data(), powerup_sfx_size())) return false;
	if (!a.add_sample("gameover", gameover_data(), gameover_size())) return false;
	return true;
}

#undef ARKANOID_ASSETS_BLOB_SIZE

} // namespace arkanoid_assets
