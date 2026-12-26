// Demo 228 - Parallax DPF por el host D de escenario (`run_stage_game`).
//
// Dos capas de tiles 3+3 (DPF) con assets propios generados en `src/prebuild.sh`
// (`assets/gen-art.mjs` -> `out/assets/228_parallax_stage/art.h`):
//   - PF1 (delante, 1:1): islas, cristales, aves y columnas con transparencia (color 0).
//   - PF2 (detras, mitad de velocidad): cielo, estrellas, montanas, bosque, agua y arena.
// El juego declara la intencion portable (`BackgroundLayer` lenta + rapida) via `StageApp`,
// y aporta el motor DPF (`TilemapWorld`) por el hook `stage_begin_dpf`; `ScrollStageHost`/
// `run_stage_game` conducen el ciclo de vida, input, audio y overlay de host.
//
// Lanzar con Git Bash:
//   bash tools/build/build-demo.sh demos/techniques/amiga/playfield/228_parallax_stage --release
//   bash tools/run/run-demo.sh demos/techniques/amiga/playfield/228_parallax_stage --release

#include <eng/api/game_api.hpp>
#include <eng/api/world.hpp>
#include <eng/platform/amiga/backend.hpp>

#include "../../../../../../out/assets/228_parallax_stage/art.h"

namespace {

namespace playfield = eng::playfield;

constexpr eng::u16 kViewW = 320u;
constexpr eng::u16 kViewH = 256u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u16 kDisplayH = 256u; // display completo lineal (sin split de Copper)
constexpr eng::u8 kPlanes = 3u;   // 3 planos por playfield (DPF 3+3 = 6 HW)
constexpr eng::u16 kWorldW = 336u;
constexpr eng::u16 kDummyBytes = (kWorldW / 8u) * kViewH * kPlanes;

// Bitmaps de geometria para las dos `BackgroundLayer` (la demo declara ventana/planos y
// velocidad de parallax; el contenido real lo pinta el motor DPF desde `art228`).
alignas(16) eng::u8 g_layer_far[kDummyBytes] {};
alignas(16) eng::u8 g_layer_near[kDummyBytes] {};

eng::graphics::ChipBitmapView<eng::PlaneTag> layer_view(eng::u8* buf) {
	eng::ChipView<eng::PlaneTag> chip {
		eng::Address<eng::MemoryKind::Chip>::from_storage(buf), kDummyBytes};
	return eng::graphics::planar_bitmap_view(chip, kWorldW, kViewH, kPlanes,
						 eng::graphics::PlaneLayout::Interleaved);
}

/// Fila de tile de PF2 (fondo lento): tabla generada por `gen-art.mjs`.
eng::u16 bg_row(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane) {
	const eng::u16 id = static_cast<eng::u16>((glyph & 15u) | ((variant & 3u) << 4u));
	return art228::kBgTiles[id][row][plane];
}
/// Fila de tile de PF1 (primer plano rapido, transparente en indice 0).
eng::u16 fg_row(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane) {
	const eng::u16 id = static_cast<eng::u16>((glyph & 15u) | ((variant & 3u) << 4u));
	return art228::kFgTiles[id][row][plane];
}

constexpr playfield::ScrollConsts kScroll {
	kTile, kTile, kDisplayH, static_cast<eng::u32>(kDisplayH) * kPlanes, kPlanes};
using MapView = playfield::FixedTileLayerMap<static_cast<eng::u16>(art228::kMapW)>;
using World = eng::scene::TilemapWorld<eng::amiga::AmigaBackend, MapView, kScroll,
				       1u, 1u, 1u, 1u, 2u, 4u>;

/// Juego de escenario: declara dos capas con parallax y mueve la camara cada frame.
struct ParallaxDemo {
	World world {};
	eng::BackgroundLayer far {};  ///< PF2: fondo lento (`parallax_shift = 1`).
	eng::BackgroundLayer near {}; ///< PF1: primer plano 1:1.
	eng::s32 cam_x = 0u;

	/// `init` del host D: registra la intencion portable (dos capas). La superficie
	/// (`app.surface()`) refleja la capa principal (la mas al fondo).
	void init(auto& app) {
		far.bitmap = eng::Bitmap {layer_view(g_layer_far)};
		far.view_w = kViewW;
		far.view_h = kViewH;
		far.y = 0;
		far.depth = 0u;
		far.parallax_shift = 1u; // mitad de velocidad respecto a la camara
		far.scroll_x = 0;
		near.bitmap = eng::Bitmap {layer_view(g_layer_near)};
		near.view_w = kViewW;
		near.view_h = kViewH;
		near.y = 0;
		near.depth = 1u;
		near.parallax_shift = 0u;
		near.scroll_x = 0;
		(void)app.add_background_layer(far);
		(void)app.add_background_layer(near);
		(void)app.surface();
	}

	/// Hook F3 del host: el juego aporta el motor DPF (`TilemapWorld`) y el host lo conduce
	/// con `App::pump_scroll_layers`/`pump_sprite_passes`. El plan `Background+Foreground`
	/// siembra geometria/paleta DPF; mapas y callbacks de fila son de la demo.
	bool stage_begin_dpf(auto& app) {
		auto& cfg = world.config();
		// Geometria/plan DPF: el plan (roles Background + Foreground) fija estrategia Dpf.
		playfield::ScrollPlan layer {};
		layer.viewport_w = kViewW;
		layer.viewport_h = kViewH;
		layer.tile_w = kTile;
		layer.tile_h = kTile;
		layer.planes = kPlanes;
		layer.display_height = kDisplayH;
		// Periodo toroidal no nulo: TilemapWorld usa camara libre (el anillo X envuelve solo).
		layer.map_period_words = static_cast<eng::u16>(art228::kMapW);
		layer.tilemap.palette = eng::PaletteWords {art228::kPalette, 16u};
		eng::scene::ScenePlan<2u> plan {};
		(void)plan.add(eng::scene::LayerRole::Background, eng::scene::LayerPlacement {}, layer);
		(void)plan.add(eng::scene::LayerRole::Foreground,
			       eng::scene::LayerPlacement {0u, 0u, 1u}, layer);
		// Especifico del motor: PF2 (map2) a mitad de velocidad en X (parallax DPF real).
		cfg.fetch_mode = 0;
		cfg.y_mode = playfield::AxisPolicy::Off;
		cfg.direction = playfield::DirectionPolicy::Bidirectional;
		cfg.linear_display = true;
		cfg.max_step = 2;
		cfg.visible_tile_bias_x = 1;
		cfg.visible_tile_bias_y = 0;
		cfg.dpf.parallax_x = true;
		cfg.dpf.parallax_x_div = 2;
		// PF1 (primer plano, delante): mapa disperso con transparencia (indice 0).
		cfg.map.cells = eng::Span<const eng::u16> {art228::kFgMap,
							  art228::kMapW * art228::kMapH};
		cfg.map.width = static_cast<eng::u16>(art228::kMapW);
		cfg.map.height = static_cast<eng::u16>(art228::kMapH);
		cfg.map.wrap_x = static_cast<eng::u16>(art228::kMapW);
		cfg.map.wrap_y = static_cast<eng::u16>(art228::kMapH);
		cfg.map.edge_tile = 0u;
		cfg.map.empty_tile = 0xffffu;
		// PF2 (fondo a 8 colores): panorama completo, toroidal.
		cfg.map2.cells = eng::Span<const eng::u16> {art228::kBgMap,
							   art228::kMapW * art228::kMapH};
		cfg.map2.width = static_cast<eng::u16>(art228::kMapW);
		cfg.map2.height = static_cast<eng::u16>(art228::kMapH);
		cfg.map2.wrap_x = static_cast<eng::u16>(art228::kMapW);
		cfg.map2.wrap_y = static_cast<eng::u16>(art228::kMapH);
		cfg.map2.edge_tile = 0u;
		cfg.map2.empty_tile = 0xffffu;
		cfg.tileset_count = 64u;
		cfg.fg_row_fn = &fg_row;
		cfg.bg_row_fn = &bg_row;
		cfg.sprite_data_bytes = 64u; // bloque DATA minimo del mundo (sin actores)
		if (!world.begin(app, plan)) {
			return false;
		}
		world.set_camera(0, 0);
		return true;
	}

	/// Avance: la camara se desplaza 1 px/frame; PF1 va 1:1 y PF2 avanza 1 px cada 2
	/// frames (`dpf.parallax_x_div = 2`). Las capas D mantienen su `scroll_x` sincronizado
	/// para que `surface()` y el plan portable reflejen la camara.
	void update(auto& app) {
		++cam_x;
		world.set_camera(cam_x, 0);
		far.scroll_x = cam_x;
		near.scroll_x = cam_x;
		(void)app.surface();
	}
};

} // namespace

/// Instancia unica en BSS: el mundo DPF (escena + capa + direccion + pasada) no cabe en pila.
ParallaxDemo g_game {};

int main() {
	// Display base pequeno (1 bit); el motor DPF compone la escena real y hace takeover.
	eng::GameDisplay display {};
	display.width = kViewW;
	display.height = 256u;
	display.color_depth = 1u;
	display.name = "PARALLAX DPF 3+3";
	display.number = 228u;
	display.version_major = 1u;
	display.version_minor = 0u;
	return eng::run_stage_game(g_game, display);
}
