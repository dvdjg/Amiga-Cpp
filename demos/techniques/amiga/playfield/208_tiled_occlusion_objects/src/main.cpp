// Demo 208: objetos Tiled con profundidad y occluders sobre Beginning Fields.
//
// La casa del fondo se cuece en la base; el árbol izquierdo (id 43) se emite
// como `foreground` con `foot_y` y la farola (id 143) como `occluder`. Los
// actores se dibujan intercalados con los props por su pie: si su `foot_y` es
// menor que el del árbol, quedan detrás; si es mayor, delante. El occluder se
// pinta después de todos los actores.
//
// El arte de los objetos lo cocina `tools/tiled/cook-objects.mjs` (planar 6
// planos + máscara 1bpp con guarda por fila y hoja par interleaved). Los props
// usan la hoja par con `Sprite` (un blit); los actores, `add_world_bitmap_masked`
// (un blit por plano). El runtime solo resuelve posición de mundo, shift fino y
// orden; no parsea Tiled ni construye un BlitJob a mano.
//
//   bash tools/build/build-demo.sh demos/techniques/amiga/playfield/208_tiled_occlusion_objects --release --clean
//   bash tools/run/run-demo.sh demos/techniques/amiga/playfield/208_tiled_occlusion_objects

#include <eng/api/api.hpp>
#include <eng/core/util/array.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/metrics.hpp>
#include <eng/debug/peripheral.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/run_status.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/graphics/blit_job.hpp>
#include <eng/graphics/bob.hpp>
#include <eng/graphics/map_sprite.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/map/objects.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <proto/exec.h>
#include <exec/execbase.h>

#include "support/gcc8_c_support.h"

#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/map_bundle.h"
#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/objects.h"
#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/collision.h"
#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/collision_shapes.h"
#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/logic_objects.h"
#include "../../../../../../out/assets/tiled/beginning-fields-objects/selected/shadow_mask.h"

struct ExecBase* SysBase = nullptr;

extern "C" {
__attribute__((used)) volatile eng::debug::RunStatus g_eng_run_status {
	eng::debug::run_status_magic,
	eng::debug::run_status_version,
	static_cast<eng::u16>(eng::debug::RunState::Cold),
	0,
	0,
};
#if defined(DEMO_BLIT_STATS)
__attribute__((used)) volatile eng::debug::FrameTelemetry g_eng_frame_telemetry { 0xffffffffu, 0u, 0u, 0u, 0u, { 0u, 0u, 0u } };
#endif
}

// Banco base interleaved (sin los dos árboles de runtime).
__asm__(".section tiles.MEMF_CHIP, \"aw\"\n"
	".globl g_tiled_bank\ng_tiled_bank:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-objects/selected/tilebank.xlimited.bin\"\n"
	".globl g_tiled_bank_size\ng_tiled_bank_size:\n"
	".long . - g_tiled_bank");
extern "C" const unsigned char g_tiled_bank[];
extern "C" const unsigned int g_tiled_bank_size;

// Máscara keep de sombra 1bpp en Chip: pase sustractivo único.
__asm__(".section shadow_mask.MEMF_CHIP, \"aw\"\n"
	".globl g_shadow_mask\ng_shadow_mask:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-objects/selected/shadow_mask.bin\"\n"
	".globl g_shadow_mask_size\ng_shadow_mask_size:\n"
	".long . - g_shadow_mask");
extern "C" const unsigned char g_shadow_mask[];
extern "C" const unsigned int g_shadow_mask_size;

// Arte de los props en hoja par interleaved (imagen+máscara+guardas), 6 planos.
__asm__(".section object_pair.MEMF_CHIP, \"aw\"\n"
	".globl g_object_pair\ng_object_pair:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-objects/selected/object_pair.bin\"\n"
	".globl g_object_pair_size\ng_object_pair_size:\n"
	".long . - g_object_pair");
extern "C" const unsigned char g_object_pair[];
extern "C" const unsigned int g_object_pair_size;

namespace {
namespace playfield = eng::playfield;

#if defined(DEMO_PROF)
#define DEMO_PROF_INIT(n) ENG_PROF_INIT(n)
#define DEMO_PROF_FRAME() ENG_PROF_FRAME()
#define DEMO_PROF_BEGIN(s) ENG_PROF_BEGIN(s)
#define DEMO_PROF_END(s) ENG_PROF_END(s)
#else
#define DEMO_PROF_INIT(n) do { (void)sizeof(n); } while (0)
#define DEMO_PROF_FRAME() do {} while (0)
#define DEMO_PROF_BEGIN(s) do { (void)sizeof(s); } while (0)
#define DEMO_PROF_END(s) do { (void)sizeof(s); } while (0)
#endif

#if defined(DEMO_BLIT_STATS)
inline void stat_name(eng::u8 slot, const char* name) {
	eng::debug::DebugPeripheral::counter_name(
		slot, static_cast<eng::u32>(reinterpret_cast<eng::usize>(name)));
}
inline void stat_value(eng::u8 slot, eng::u32 value) {
	eng::debug::DebugPeripheral::counter_value(slot, value);
}
#define DEMO_STAT_NAME(slot, name) stat_name(slot, name)
#define DEMO_STAT_VALUE(slot, value) stat_value(slot, value)
#else
#define DEMO_STAT_NAME(slot, name) do { (void)sizeof(slot); } while (0)
#define DEMO_STAT_VALUE(slot, value) do { (void)sizeof(value); } while (0)
#endif

#ifndef TILED_MAP_TILE_W
#define TILED_MAP_TILE_W 16u
#endif
#ifndef TILED_MAP_TILE_H
#define TILED_MAP_TILE_H TILED_MAP_TILE_W
#endif
static_assert(TILED_MAP_TILE_W == TILED_MAP_TILE_H,
	      "la demo exige tiles cuadrados");
constexpr eng::u16 kTile = TILED_MAP_TILE_W;
constexpr eng::u16 kViewportW = 320u;
constexpr eng::u16 kViewportH = 256u; // total: 208 de campo + 48 de HUD
constexpr eng::u16 kFieldH = kViewportH - 48u;
constexpr eng::u16 kDisplayH = 288u;  // anillo: 208 visibles + 2 filas de staging
constexpr eng::s32 kCameraX = 200;    // ventana sobre la casa y los árboles
constexpr eng::s32 kCameraY = 50;    // sube el cartel y el cruce a la ventana visible
constexpr eng::u8 kPlanes = TILED_MAP_PLANES;
constexpr eng::u16 kPaletteCount = (kPlanes == 6u) ? 32u : (1u << kPlanes);
constexpr eng::debug::Version kVersion {1u, 0u};
constexpr bool kUseActorPair = true; // hoja par de un blit para actores
constexpr eng::u32 kReadyDetail = 0x20800000u;

// Anillo vertical de 288: el mapa (640 px) se recorre en Y; X lo resuelve el
// display con el anillo de 352 columnas.
constexpr eng::playfield::ScrollConsts kScrollConsts {
	kTile, kTile, kDisplayH, kDisplayH * kPlanes, kPlanes};

enum class Fail : eng::u32 {
	Memory = 0x00020801u,
	MapAsset = 0x00020802u,
	SceneBegin = 0x00020803u,
	Fill = 0x00020804u,
	Scroll = 0x00020805u,
	ComposeInit = 0x00020806u,
	ObjectDraw = 0x00020807u,
	ActorArt = 0x00020808u,
	Blitter = 0x00020809u,
	ComposeFrame = 0x0002080au,
	Gameplay = 0x0002080bu,
};

eng::u16 g_palette[32] {};
eng::u16 g_hud_palette[16] {};
eng::u8 g_actor_colors[7] {};

void build_palette(const eng::Level& level) {
	const eng::Level::AssetView& map = level.asset();
	const eng::u16 count = map.palette_count() < kPaletteCount ? map.palette_count() : kPaletteCount;
	for (eng::u16 i = 0u; i < count; ++i) g_palette[i] = map.palette_word(i);
	// Colores deseados del explorador, resueltos por cercanía contra la paleta
	// del mapa. No se fijan índices de una paleta concreta: el mismo actor
	// funciona con cualquier mapa y cualquier orden de cuantización.
	static constexpr eng::u8 kDesired[7][3] = {
		{0u, 0u, 0u},
		{85u, 68u, 51u},
		{170u, 153u, 204u},
		{221u, 170u, 102u},
		{221u, 187u, 136u},
		{238u, 102u, 85u},
		{102u, 187u, 221u},
	};
	g_actor_colors[0] = 0u;
	for (eng::u8 slot = 1u; slot < 7u; ++slot) {
		eng::u32 best = 1u, best_d = 0xffffffffu;
		for (eng::u16 i = 1u; i < count; ++i) {
			const eng::u16 word = g_palette[i];
			const eng::s32 dr = static_cast<eng::s32>(((word >> 8u) & 0xfu) * 17u) - kDesired[slot][0];
			const eng::s32 dg = static_cast<eng::s32>(((word >> 4u) & 0xfu) * 17u) - kDesired[slot][1];
			const eng::s32 db = static_cast<eng::s32>((word & 0xfu) * 17u) - kDesired[slot][2];
			const eng::u32 d = static_cast<eng::u32>(dr * dr + dg * dg + db * db);
			if (d < best_d) { best_d = d; best = i; }
		}
		g_actor_colors[slot] = static_cast<eng::u8>(best);
	}
}

eng::u8 actor_color(eng::u8 slot) {
	return slot < 7u ? g_actor_colors[slot] : 0u;
}

// --- Actor procedural ---------------------------------------------------------------
// Explorador de 16x24 con 16 px de guarda a la derecha: la fila del sheet mide
// 2 palabras (arte + guarda) y el Blitter puede desplazar 0..15 px sin arrastrar
// bits de la fila siguiente. Colores del perfil EHB base (1..31); 0 = transparente.
// La pareja rojo/naranja/azul contrasta con el verde del árbol y el ocre del suelo.
constexpr eng::u16 kActorVisibleW = 16u;
constexpr eng::u16 kActorH = 24u;
constexpr eng::u16 kActorW = 32u; // arte 16 + 16 de guarda
constexpr eng::u16 kActorRowWords = kActorW / 16u;

// Índices de la paleta canónica EHB de Beginning Fields. El arte procedural
// usa la mitad base (0..31), así que los colores deben elegirse de esa tabla;
// 17/24/26/28 son ocres y amarillos y teñían de naranja la túnica.
// Slots semánticos del actor: el arte se construye en compilación y los
// índices reales se resuelven contra la paleta generada del mapa en init.
constexpr eng::u8 kActorInk = 1u;      // contorno, cinturón y botas
constexpr eng::u8 kActorHatBand = 2u;  // cinta del sombrero
constexpr eng::u8 kActorSkin = 3u;     // cara y brazos
constexpr eng::u8 kActorArm = 4u;      // antebrazos
constexpr eng::u8 kActorTunic = 5u;    // túnica
constexpr eng::u8 kActorLegs = 6u;     // pantalón

[[nodiscard]] constexpr eng::u8 actor_pixel(eng::u16 y, eng::u16 x, bool step) noexcept {
	if (x >= kActorVisibleW || y >= kActorH) return 0u;

	// Sombrero (filas 0..3).
	if (y < 4u) {
		if (x >= 4u && x < 12u) return (y == 3u) ? kActorHatBand : kActorInk;
		return 0u;
	}
	// Cara (filas 4..7).
	if (y < 8u) {
		if (x >= 5u && x < 11u) {
			if (x == 5u || x == 10u) return kActorInk;
			if (y == 5u && (x == 6u || x == 9u)) return kActorInk; // ojos
			return kActorSkin;
		}
		return 0u;
	}
	// Torso (filas 8..16): túnica roja, cinturón y brazos.
	if (y < 17u) {
		if (x >= 5u && x < 11u) return (y == 12u) ? kActorInk : kActorTunic;
		if (x == 4u || x == 11u) return (y < 15u) ? kActorSkin : kActorArm;
		return 0u;
	}
	// Piernas (17..21): zancada alterna; botas (22..23).
	const eng::s16 shift = step ? 1 : -1;
	if (y < 22u) {
		if (x >= static_cast<eng::u16>(5 + shift) && x < static_cast<eng::u16>(8 + shift)) return kActorLegs;
		if (x >= static_cast<eng::u16>(8 - shift) && x < static_cast<eng::u16>(11 - shift)) return kActorLegs;
		return 0u;
	}
	const eng::u16 foot_shift = step ? 1u : 0u;
	if (x >= 4u + foot_shift && x < 8u + foot_shift) return kActorInk;
	if (x >= 8u - foot_shift && x < 12u - foot_shift) return kActorInk;
	return 0u;
}

template <eng::u16 W, eng::u16 H, eng::u8 Planes, class Fn>
[[nodiscard]] constexpr auto make_sheet(Fn pixel) {
	constexpr eng::u16 kW = W / 16u;
	eng::util::Array<eng::u16, static_cast<eng::usize>(Planes) * H * kW> out {};
	for (eng::u16 y = 0u; y < H; ++y) {
		for (eng::u16 x = 0u; x < W; ++x) {
			const eng::u8 color = static_cast<eng::u8>(pixel(y, x) & 0x1fu);
			if (color == 0u) continue;
			for (eng::u8 p = 0u; p < Planes; ++p) {
				if ((color & static_cast<eng::u8>(1u << p)) == 0u) continue;
				const eng::usize at = (static_cast<eng::usize>(p) * H + y) * kW + (x >> 4u);
				out[at] = static_cast<eng::u16>(out[at] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
			}
		}
	}
	return out;
}

template <eng::u16 W, eng::u16 H, class Fn>
[[nodiscard]] constexpr auto make_mask(Fn pixel) {
	constexpr eng::u16 kW = W / 16u;
	eng::util::Array<eng::u16, static_cast<eng::usize>(H) * kW> out {};
	for (eng::u16 y = 0u; y < H; ++y) {
		for (eng::u16 x = 0u; x < W; ++x) {
			if (pixel(y, x) == 0u) continue;
			const eng::usize at = static_cast<eng::usize>(y) * kW + (x >> 4u);
			out[at] = static_cast<eng::u16>(out[at] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
		}
	}
	return out;
}

constexpr auto kActorIdle = make_sheet<kActorW, kActorH, kPlanes>([](eng::u16 y, eng::u16 x) {
	return actor_pixel(y, x, false);
});
constexpr auto kActorStep = make_sheet<kActorW, kActorH, kPlanes>([](eng::u16 y, eng::u16 x) {
	return actor_pixel(y, x, true);
});
constexpr auto kActorMask = make_mask<kActorW, kActorH>([](eng::u16 y, eng::u16 x) {
	return actor_pixel(y, x, false);
});

// --- Actores -----------------------------------------------------------------------
struct Walker {
	static constexpr eng::u8 kPathCount = 14u;
	eng::s16 x = 0;
	eng::s16 y = 0;
	eng::u8 target = 1u;
	eng::u8 step = 0u;
	eng::u8 phase = 0u;
	eng::u8 tick = 0u;
	eng::s16 painted_x = 0;
	eng::s16 painted_y = 0;
	bool saved = false;
	bool active = true; // false = explorador de guardia, ya horneado en el anillo

	[[nodiscard]] eng::s16 foot_y() const noexcept {
		return static_cast<eng::s16>(y + static_cast<eng::s16>(kActorH));
	}
	/// Avanza un píxel por eje. Si la posición candidata choca con la máscara o
	/// una shape del nivel, ese eje no se aplica y se salta el waypoint para no
	/// quedar bloqueado en una ruta predefinida.
	/// \param level nivel con colisión ligada; sin colisión se mueve igual.
	void update(const eng::Level& level) noexcept {
		// Ruta en mundo (píxeles). El tramo x=272 cruza el pie del árbol ordenado
		// (id 43): y=55..65 queda detrás (pie < 90) y y=66..80 delante. El tramo
		// (280,170) cruza el borde derecho del cartel con el pie del actor por
		// debajo del cartel (foot_y 194 < 203), así se ejerce la oclusión parcial
		// por detrás; el guardia horneado cubre y=160 y el árbol/lámpara prueban el orden.
		static constexpr eng::s16 kPathX[kPathCount] = {
			280, 320, 300, 320, 320, 272, 272, 272, 230, 280, 230, 280, 310, 230};
		static constexpr eng::s16 kPathY[kPathCount] = {
			190, 190, 160, 190, 60, 55, 65, 80, 80, 170, 190, 190, 190, 190};
		const eng::s16 tx = kPathX[target];
		const eng::s16 ty = kPathY[target];
		const eng::s16 nx = x != tx ? static_cast<eng::s16>(x + (tx > x ? 1 : -1)) : x;
		const eng::s16 ny = y != ty ? static_cast<eng::s16>(y + (ty > y ? 1 : -1)) : y;
		bool blocked = false;
		if (nx != x) {
			if (level.rect_free(nx, y, kActorVisibleW, kActorH)) x = nx;
			else blocked = true;
		}
		if (ny != y) {
			if (level.rect_free(x, ny, kActorVisibleW, kActorH)) y = ny;
			else blocked = true;
		}
		if (blocked) target = static_cast<eng::u8>((target + 1u) % kPathCount);
		else if (x == tx && y == ty) target = static_cast<eng::u8>((target + 1u) % kPathCount);
		++tick;
		if ((tick & 7u) == phase) step ^= 1u;
	}
};

struct ActorArt {
	const eng::u16* sheet = nullptr;
	const eng::u16* mask = nullptr;
	eng::u16 width = kActorVisibleW;
	eng::u16 height = kActorH;
	eng::u16 row_words = kActorRowWords;
	eng::u8 planes = kPlanes;
};

struct DemoGame {
	eng::Level m_level {};
	eng::Level::LayerView m_layer {};
	eng::map::MapObjectsView m_objects {};
	eng::map::TileCollisionView m_collision {};

	using Scene = playfield::XlimitedScene<kScrollConsts, eng::Level::LayerView>;
	using Presenter = playfield::LevelPresenter<kScrollConsts, eng::amiga::AmigaBackend>;
	struct FramePass final : playfield::LevelFramePass<Scene> {
		DemoGame* game = nullptr;
		explicit FramePass(DemoGame& owner) noexcept : game(&owner) {}
		bool draw_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&) override;
		bool after_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&,
				  eng::Span<const eng::graphics::DirtyRect>) override;
	};

	playfield::XlimitedScene<kScrollConsts, eng::Level::LayerView> scene {};
	playfield::XlimitedSceneConfigT<eng::Level::LayerView> scene_cfg {};
	Presenter presenter {m_level, scene};
	FramePass frame_pass {*this};
	eng::graphics::FramePlan plan {};
	eng::debug::HostHud host_hud {};

	Walker m_walkers[2] {};
	ActorArt m_actor_art[2] {};
	eng::Block<eng::MaskTag, eng::MemoryKind::Chip> m_actor_sheet[2] {};
	eng::Block<eng::MaskTag, eng::MemoryKind::Chip> m_actor_mask {};
	eng::Block<eng::BobTag, eng::MemoryKind::Chip> m_actor_pair[2] {};
	eng::graphics::Sprite m_actor_pair_sprites[2] {};
	eng::graphics::MapSpriteCache<4> m_actor_cache {};
	eng::u16 m_actor_cache_index[2][2] {{0xffffu, 0xffffu}, {0xffffu, 0xffffu}};
	eng::graphics::Sprite m_prop_sprites[TILED_MAP_OBJECT_IMAGE_COUNT] {};
	eng::map::StaticObjectLayer m_static_objects {};
	eng::graphics::BobTarget m_bob_target {};
	eng::u16 m_stat_props = 0u;
	eng::u16 m_stat_actors = 0u;
	eng::u16 m_stat_occluders = 0u;

	bool ready = false;

	bool upload_actor_art(eng::amiga::AmigaBackend& backend) {
		const eng::usize sheet_words = static_cast<eng::usize>(kPlanes) * kActorH * kActorRowWords;
		const eng::usize mask_words = static_cast<eng::usize>(kActorH) * kActorRowWords;
		m_actor_sheet[0] = backend.memory_manager().chip().reserve<eng::MaskTag>(
			static_cast<eng::u32>(sheet_words * 2u), 16u);
		m_actor_sheet[1] = backend.memory_manager().chip().reserve<eng::MaskTag>(
			static_cast<eng::u32>(sheet_words * 2u), 16u);
		m_actor_mask = backend.memory_manager().chip().reserve<eng::MaskTag>(
			static_cast<eng::u32>(mask_words * 2u), 16u);
		if (!m_actor_sheet[0].valid() || !m_actor_sheet[1].valid() || !m_actor_mask.valid()) return false;
		const auto idle = m_actor_sheet[0].view.as_words();
		const auto step = m_actor_sheet[1].view.as_words();
		const auto mask = m_actor_mask.view.as_words();
		for (eng::usize i = 0u; i < sheet_words; ++i) { idle[i] = 0u; step[i] = 0u; }
		for (eng::usize i = 0u; i < mask_words; ++i) mask[i] = 0u;
		for (eng::u16 y = 0u; y < kActorH; ++y) {
			for (eng::u16 x = 0u; x < kActorVisibleW; ++x) {
				const eng::u8 slot = actor_pixel(y, x, false);
				const eng::u8 color = actor_color(slot);
				if (slot != 0u) mask[y * kActorRowWords + (x >> 4u)] |=
					static_cast<eng::u16>(0x8000u >> (x & 15u));
				if (color == 0u) continue;
				for (eng::u8 p = 0u; p < kPlanes; ++p) {
					if ((color & static_cast<eng::u8>(1u << p)) == 0u) continue;
					idle[(static_cast<eng::usize>(p) * kActorH + y) * kActorRowWords +
						(x >> 4u)] |= static_cast<eng::u16>(0x8000u >> (x & 15u));
				}
			}
		}
		for (eng::u16 y = 0u; y < kActorH; ++y) {
			for (eng::u16 x = 0u; x < kActorVisibleW; ++x) {
				const eng::u8 slot = actor_pixel(y, x, true);
				const eng::u8 color = actor_color(slot);
				if (color == 0u) continue;
				for (eng::u8 p = 0u; p < kPlanes; ++p) {
					if ((color & static_cast<eng::u8>(1u << p)) == 0u) continue;
					step[(static_cast<eng::usize>(p) * kActorH + y) * kActorRowWords +
						(x >> 4u)] |= static_cast<eng::u16>(0x8000u >> (x & 15u));
				}
			}
		}
		for (eng::u8 f = 0u; f < 2u; ++f) {
			m_actor_art[f].sheet = reinterpret_cast<const eng::u16*>(m_actor_sheet[f].data());
			m_actor_art[f].mask = reinterpret_cast<const eng::u16*>(m_actor_mask.data());
			m_actor_art[f].width = kActorVisibleW;
			m_actor_art[f].height = kActorH;
			m_actor_art[f].row_words = kActorRowWords;
			m_actor_art[f].planes = kPlanes;
		}
		return true;
	}

	bool build_actor_pair_sprites(eng::amiga::AmigaBackend& backend) {
		for (eng::u8 f = 0u; f < 2u; ++f) {
			eng::util::Array<eng::u8, static_cast<eng::usize>(kActorVisibleW) * kActorH> pixels {};
			eng::util::Array<eng::u8, static_cast<eng::usize>(kActorVisibleW) * kActorH> mask {};
			for (eng::u16 y = 0u; y < kActorH; ++y) {
				for (eng::u16 x = 0u; x < kActorVisibleW; ++x) {
					const eng::u8 slot = actor_pixel(y, x, f != 0u);
					pixels[static_cast<eng::usize>(y) * kActorVisibleW + x] = actor_color(slot);
					mask[static_cast<eng::usize>(y) * kActorVisibleW + x] = slot != 0u ? 1u : 0u;
				}
			}
			eng::util::Array<eng::u16, static_cast<eng::usize>(kActorH) * kPlanes * 4u> pair {};
			eng::graphics::pack_interleaved_pair<kActorVisibleW, kActorH, kPlanes>(
				pixels.data(), mask.data(), pair.data());
			const eng::u32 bytes = static_cast<eng::u32>(pair.size() * 2u);
			m_actor_pair[f] = backend.memory_manager().chip().reserve<eng::BobTag>(bytes, 16u);
			if (!m_actor_pair[f].valid()) return false;
			const auto words = m_actor_pair[f].view.as_words();
			for (eng::usize i = 0u; i < pair.size(); ++i) words[i] = pair[i];
			eng::graphics::Bob bob {};
			bob.sheet = m_actor_pair[f].mem_view();
			bob.width = static_cast<eng::u16>(kActorVisibleW * 2u);
			bob.height = kActorH;
			bob.planes = kPlanes;
			bob.frame_count = 1u;
			bob.layout = eng::graphics::BobLayout::Interleaved;
			bob.draw = eng::graphics::BobDraw::CookieCut;
			bob.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
			m_actor_pair_sprites[f] = eng::graphics::Sprite {bob, bytes, 0u};
		}
		return true;
	}

	bool init_actor_cache(eng::amiga::AmigaBackend& backend) {
		m_actor_cache.configure(backend.memory_manager().chip(), 60u);
		for (eng::u8 slot = 0u; slot < 2u; ++slot) {
			for (eng::u8 frame = 0u; frame < 2u; ++frame) {
				const eng::u16 index = m_actor_cache.add(
					m_actor_pair_sprites[frame], 0, 0, 0, 0,
					static_cast<eng::u16>(slot), kActorVisibleW, kActorH);
				if (index == 0xffffu) return false;
				m_actor_cache_index[slot][frame] = index;
			}
		}
		return true;
	}

	bool build_prop_sprites() {
		for (eng::u16 i = 0u; i < TILED_MAP_OBJECT_IMAGE_COUNT; ++i) {
			const eng::map::MapObjectImageView& image = m_objects.image(i);
			const eng::u32 bytes = static_cast<eng::u32>(image.height) * kPlanes *
				static_cast<eng::u32>(4u * (image.width / 16u)) * 2u;
			const eng::u32 off = kMapObjectPairWordOffset[i] * 2u;
			eng::graphics::Bob bob {};
			bob.sheet = eng::ChipView<eng::BobTag> {
				eng::Address<eng::MemoryKind::Chip>::from_storage(g_object_pair + off), bytes};
			bob.width = static_cast<eng::u16>(image.width * 2u);
			bob.height = image.height;
			bob.planes = kPlanes;
			bob.frame_count = 1u;
			bob.layout = eng::graphics::BobLayout::Interleaved;
			bob.draw = eng::graphics::BobDraw::CookieCut;
			bob.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
			m_prop_sprites[i] = eng::graphics::Sprite {bob, bytes, 0u};
		}
		return true;
	}

	/// Dibuja una hoja par interleaved en coordenadas de mundo. La traducción
	/// mundo → ventana → anillo vive en `MapSpriteView`, no en la demo.
	bool draw_sprite(eng::graphics::FramePlan& frame_plan, const eng::graphics::Sprite& sprite,
			 eng::u16 visible_w, eng::s32 world_x, eng::s32 world_y) {
		const eng::graphics::MapSpriteView view =
			scene.map_sprite_view(m_bob_target.width, m_bob_target.height);
		const eng::graphics::MapSpritePlacement placement =
			eng::graphics::place_map_sprite(static_cast<eng::s16>(world_x),
						       static_cast<eng::s16>(world_y), visible_w,
						       sprite.height(), view);
		return eng::graphics::draw_map_sprite(frame_plan, sprite, m_bob_target, 0u,
						      placement, view.ring_height);
	}

	eng::graphics::MapSpriteView actor_view() const noexcept {
		return scene.map_sprite_view(m_bob_target.width, m_bob_target.height);
	}

	/// Restaura los dos frames posibles antes de ordenar props/actores. El
	/// buffer de save-under lo administra `MapSpriteCache` y se libera al banco
	/// cuando el actor lleva 60 frames oculto.
	bool restore_actor_under(eng::graphics::FramePlan& frame_plan, eng::u8 slot) {
		Walker& walker = m_walkers[slot];
		if (!walker.active) return true;
		bool ok = true;
		for (eng::u8 frame = 0u; frame < 2u; ++frame) {
			const eng::u16 index = m_actor_cache_index[slot][frame];
			if (index == 0xffffu) continue;
			if (!m_actor_cache.restore(frame_plan, m_bob_target, actor_view(), index)) {
				ok = false;
			}
		}
		walker.saved = false;
		if (ok) eng::debug::metrics.add(eng::debug::Metric::ActorRestores, 1u);
		return ok;
	}

	bool behind_guard(const Walker& walker) const {
		// Guardia horneado en (300,170), 16x24; su pie está en 194. Si el pie
		// del móvil queda por encima, el guardia debe cubrirlo con un overlay
		// opaco; no se oculta el actor (eso producía saltos al entrar/salir).
		return walker.foot_y() <= 194 &&
		       walker.x < static_cast<eng::s16>(300 + kActorVisibleW) &&
		       walker.x + static_cast<eng::s16>(kActorVisibleW) > 300;
	}



	/// Repinta el guardia estático únicamente cuando el móvil pasa por detrás.
	/// La base ya contiene al guardia; este blit sin save-under cubre la parte
	/// del actor que quedaría tapada, sin ocultarlo ni restaurar nada.
	bool draw_guard_overlay(eng::graphics::FramePlan& frame_plan) {
		const eng::s32 guard_x = 300 % static_cast<eng::s32>(m_bob_target.width);
		const eng::s32 guard_y = 170 % static_cast<eng::s32>(m_bob_target.height);
		const bool ok = m_actor_pair_sprites[0].draw(
			frame_plan, m_bob_target, 0u, static_cast<eng::s16>(guard_x),
			static_cast<eng::s16>(guard_y));
		if (ok) {
			eng::debug::metrics.add(eng::debug::Metric::GuardOverlays, 1u);
			eng::debug::metrics.event(eng::debug::Metric::GuardOverlays, 1u);
		}
		return ok;
	}

	bool draw_actor(eng::graphics::FramePlan& frame_plan, Walker& walker, eng::u8 slot) {
#if defined(DEMO_BLIT_STATS)
		++m_stat_actors;
#endif
		const eng::u8 frame = walker.step != 0u ? 1u : 0u;
		// El móvil usa save-under; el guardia está horneado y se repinta como
		// overlay solo cuando el móvil le pasa por detrás.
		if constexpr (kUseActorPair) {
			const eng::u16 index = m_actor_cache_index[slot][frame];
			if (index == 0xffffu) return false;
			m_actor_cache.set_world(index, walker.x, walker.y);
			if (!m_actor_cache.draw(frame_plan, m_bob_target, actor_view(), index)) {
				return false;
			}
			if (m_actor_cache.visible(index)) {
				eng::debug::metrics.add(eng::debug::Metric::ActorDraws, 1u);
			}
			return true;
		}
		const ActorArt& art = m_actor_art[frame];
		const eng::s32 mapw = static_cast<eng::s32>(m_layer.width) * static_cast<eng::s32>(kTile);
		eng::s32 sx = (walker.x - scene.bg().mapposx()) % mapw;
		if (sx < 0) sx += mapw;
		if (sx + static_cast<eng::s32>(art.width) > static_cast<eng::s32>(kViewportW)) return true;
		eng::s32 sy = (walker.y - scene.bg().display_offset()) % static_cast<eng::s32>(kDisplayH);
		if (sy < 0) sy += static_cast<eng::s32>(kDisplayH);
		if (sy >= static_cast<eng::s32>(kFieldH) &&
		    sy + static_cast<eng::s32>(art.height) <= static_cast<eng::s32>(kDisplayH)) {
			return true;
		}
		const eng::u32 plane_words = static_cast<eng::u32>(art.row_words) * art.height;
		const eng::Span<const eng::u16> src {art.sheet, static_cast<eng::usize>(plane_words) * art.planes};
		const eng::Span<const eng::u16> mask {art.mask, static_cast<eng::usize>(plane_words)};
		const bool ok = scene.bg().add_world_bitmap_masked(
			frame_plan, src, mask, walker.x, walker.y, art.width, art.height,
			static_cast<eng::u16>(art.row_words * 2u), plane_words * 2u, art.planes,
			static_cast<eng::u8>(walker.x & 15));
		if (ok) eng::debug::metrics.add(eng::debug::Metric::ActorDraws, 1u);
		return ok;
	}

	bool draw_actors_pass(eng::graphics::FramePlan& frame_plan) {
		DEMO_PROF_BEGIN(1u);
		for (eng::u8 slot = 0u; slot < 2u; ++slot) {
			if (!restore_actor_under(frame_plan, slot)) return false;
		}
		DEMO_PROF_END(1u);
		DEMO_PROF_BEGIN(2u);
		eng::u8 order[2] = {0u, 1u};
		if (m_walkers[order[0]].foot_y() > m_walkers[order[1]].foot_y()) {
			const eng::u8 t = order[0];
			order[0] = order[1];
			order[1] = t;
		}
		for (eng::u8 k = 0u; k < 2u; ++k) {
			Walker& walker = m_walkers[order[k]];
			if (walker.active && !draw_actor(frame_plan, walker, order[k])) return false;
		}
		DEMO_PROF_END(2u);
		return true;
	}

	bool after_actors_pass(eng::graphics::FramePlan& frame_plan) {
		DEMO_PROF_BEGIN(2u);
		const eng::map::ActorFootprint actors[2] {
			{m_walkers[0].x, m_walkers[0].y, kActorVisibleW, kActorH, m_walkers[0].foot_y(), m_walkers[0].active},
			{m_walkers[1].x, m_walkers[1].y, kActorVisibleW, kActorH, m_walkers[1].foot_y(), m_walkers[1].active},
		};
		if (!m_static_objects.draw_overlays(frame_plan, m_bob_target, actor_view(),
						      eng::Span<const eng::map::ActorFootprint> {actors, 2u})) return false;
		if (m_walkers[1].active && behind_guard(m_walkers[1]) &&
		    !draw_guard_overlay(frame_plan)) return false;
		DEMO_PROF_END(2u);
		return true;
	}

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		DEMO_PROF_INIT(8u);
		DEMO_STAT_NAME(0u, "jobs");
		DEMO_STAT_NAME(1u, "words");
		DEMO_STAT_NAME(2u, "masked");
		DEMO_STAT_NAME(3u, "copy");
		DEMO_STAT_NAME(4u, "props");
		DEMO_STAT_NAME(5u, "actors");
		DEMO_STAT_NAME(6u, "occluders");
		eng::debug::mark_init_started(g_eng_run_status);
		if (!backend.configure_memory({104u * 1024u, 16u * 1024u, 0u})) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Memory);
			return;
		}
		if (!m_level.open({kMapBundle, sizeof(kMapBundle)})) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		if (m_level.asset().planes() != kPlanes || !m_level.asset().palette_count()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		m_layer = m_level.base();
		m_collision.bind({kTileCollision, sizeof(kTileCollision)}, TILED_COLLISION_W,
				 TILED_COLLISION_H);
		m_level.bind_collision(m_collision);
#if TILED_COLLISION_SHAPE_COUNT > 0
		m_level.bind_shapes({kTileCollisionShapes, TILED_COLLISION_SHAPE_COUNT});
#endif
		m_objects = eng::map::MapObjectsView {
			eng::Span<const eng::map::MapObjectView> {kMapObjects, TILED_MAP_OBJECT_COUNT},
			eng::Span<const eng::map::MapObjectImageView> {kMapObjectImages, TILED_MAP_OBJECT_IMAGE_COUNT},
			TILED_MAP_OBJECT_FOREGROUND_COUNT};
		if (!m_objects.valid() || m_objects.image_count() == 0u) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		m_level.bind_objects(m_objects);
		m_level.bind_logic_objects(eng::map::MapLogicObjectsView {
			eng::Span<const eng::map::MapLogicObjectView> {kMapLogicObjects, TILED_MAP_LOGIC_COUNT}});
		// Gate T6: la tabla tipada del cooker debe traer el collider del árbol y
		// su shape debe bloquear el rectángulo del actor que lo cruza.
		if (m_level.stats().logic_objects != TILED_MAP_LOGIC_COUNT ||
		    m_level.logic_objects().count_of(eng::map::MapObjectKind::Collider) != 1u ||
		    m_level.collision().shapes().size() != TILED_COLLISION_SHAPE_COUNT ||
		    m_level.rect_free(240, 40, kActorVisibleW, kActorH)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Gameplay);
			return;
		}
		build_palette(m_level);
		if (!upload_actor_art(backend) || !build_actor_pair_sprites(backend) ||
		    !init_actor_cache(backend) || !build_prop_sprites()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ActorArt);
			return;
		}

		scene_cfg.viewport_w = kViewportW;
		scene_cfg.viewport_h = kViewportH;
		scene_cfg.hud.height = 48u;
		scene_cfg.hud.planes = 4u;
		scene_cfg.hud.palette = g_hud_palette;
		scene_cfg.tile_width = kTile;
		scene_cfg.tile_height = kTile;
		scene_cfg.planes = m_level.asset().planes();
		scene_cfg.fetch_mode = 0u;
		scene_cfg.y_mode = playfield::AxisPolicy::Ring;
		scene_cfg.direction = playfield::DirectionPolicy::Bidirectional;
		scene_cfg.display_height = kDisplayH;
		scene_cfg.max_step = 1u;
		scene_cfg.map = m_layer;
		scene_cfg.tileset_count = m_level.asset().tile_count();
		scene_cfg.blocks_prebuilt = g_tiled_bank;
		scene_cfg.blocks_prebuilt_size = g_tiled_bank_size;
		scene_cfg.palette = g_palette;

		if (!scene.begin(backend.memory_manager(), scene_cfg)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::SceneBegin);
			return;
		}
		m_bob_target = scene.sprite_context().targets[0];
		m_static_objects.bind(m_objects, eng::Span<const eng::graphics::Sprite> {
			m_prop_sprites, TILED_MAP_OBJECT_IMAGE_COUNT});
		if (!scene.fill(backend, plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Fill);
			return;
		}
		if (!scene.pre_scroll(backend, plan, kCameraX, kCameraY)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Scroll);
			return;
		}
		scene.bg().set_camera(kCameraX, kCameraY);
		if (g_shadow_mask_size != TILED_SHADOW_BYTES) {
			eng::debug::mark_failed(g_eng_run_status, Fail::MapAsset);
			return;
		}
		const eng::map::ShadowMaskView shadow {
			eng::as_chip(eng::MaskBytes {g_shadow_mask, TILED_SHADOW_BYTES}),
			TILED_SHADOW_W, TILED_SHADOW_H, TILED_SHADOW_ROW_BYTES};
		if (!eng::map::ShadowMaskLayer::paint_cpu(m_bob_target, shadow, kCameraX, kCameraY)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ObjectDraw);
			return;
		}
		m_level.bind_shadow(shadow, kCameraX, kCameraY,
				    eng::map::ShadowMaskRoute::Cpu);
		// Todos los props estáticos (incluido el cartel) se pintan una sola vez.
		// El actor solo paga su save-under; los props no se reblitean por frame.
		plan.clear();
		if (!m_static_objects.draw_static(plan, m_bob_target, actor_view())) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ObjectDraw);
			return;
		}
		if (plan.blit_job_count() != 0u && !backend.execute_frame_plan(plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Blitter);
			return;
		}
		plan.clear();
		// El explorador de guardia es estático: se pinta una vez en el anillo.
		// Cuando el móvil queda por detrás, se repinta solo su silueta encima;
		// no se oculta el actor ni se paga su save-under por frame.
		plan.clear();
		const eng::s32 guard_x = 300 % static_cast<eng::s32>(m_bob_target.width);
		const eng::s32 guard_y = 170 % static_cast<eng::s32>(m_bob_target.height);
		if (!m_actor_pair_sprites[0].draw(plan, m_bob_target, 0u,
				static_cast<eng::s16>(guard_x), static_cast<eng::s16>(guard_y))) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ActorArt);
			return;
		}
		if (plan.blit_job_count() != 0u && !backend.execute_frame_plan(plan)) {
			eng::debug::mark_failed(g_eng_run_status, Fail::Blitter);
			return;
		}
		plan.clear();
		m_walkers[0] = Walker {300, 170, 0u, 0u, 0u, 0u, 0, 0, false, false};
		// El actor móvil arranca a la izquierda del cartel (id 89) y lo cruza por
		// delante; el guardia horneado queda como oclusor de su tramo trasero.
		m_walkers[1] = Walker {220, 190, 1u, 0u, 3u, 0u, 0, 0, false, true};
		if (!scene.compose()) {
			eng::debug::mark_failed(g_eng_run_status, Fail::ComposeInit);
			return;
		}
		scene.takeover(backend);
		presenter.set_frame_pass(frame_pass);
		presenter.set_static_display(true);
		presenter.set_compose_each_frame(false);
		ready = true;
		eng::debug::mark_ready(g_eng_run_status, kReadyDetail);
	}

	void update(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!ready) return;
		DEMO_PROF_FRAME();
		eng::debug::metrics.begin_frame(context.frame.frame_index);
#if defined(DEMO_BLIT_STATS)
		m_stat_props = 0u;
		m_stat_actors = 0u;
		m_stat_occluders = 0u;
#endif
		DEMO_PROF_BEGIN(0u);
		for (auto& walker : m_walkers) {
			if (walker.active) walker.update(m_level);
		}
		DEMO_PROF_END(0u);

		// El presenter externo ejecuta pass de actores + after_actors; el display
		// y la Copperlist ya están publicados (208 usa cámara fija).
		presenter.frame(backend);
		m_actor_cache.tick();
		const eng::graphics::BlitBudget& budget =
			presenter.actor_plan().blit_budget();
		// La cámara y la Copperlist son fijas: solo se recompone/reinstala al
		// arrancar. Los blits del actor escriben en el anillo ya publicado.
		eng::u16 split = m_objects.foreground_count();
		host_hud.tick(context.frame.frame_index, eng::debug::prof_clock());
		if ((context.frame.frame_index & 15u) == 0u) {
			DEMO_PROF_BEGIN(5u);
			eng::util::TextLine<160> stats;
			const eng::LevelStats& level_stats = m_level.stats();
			stats << "F=" << context.frame.frame_index << " SPLIT=" << split
			      << " A0=" << m_walkers[0].foot_y() << " A1=" << m_walkers[1].foot_y()
			      << " C=" << static_cast<eng::u16>(m_level.collision().shapes().size())
			      << " L=" << level_stats.logic_objects
			      << " S=" << static_cast<eng::u16>(level_stats.shadow_route)
			      << " M=" << level_stats.shadow_width << 'x' << level_stats.shadow_height
			      << " B=" << level_stats.shadow_bytes;
#if defined(DEMO_BLIT_STATS)
			stats << " J=" << budget.jobs << " W=" << budget.words
			      << " P=" << m_stat_props << " A=" << m_stat_actors << " O=" << m_stat_occluders;
#endif
			host_hud.draw(backend.debug(), "208 TILED OCCLUSION", kVersion,
				      context.frame.frame_index, eng::debug::prof_clock(), stats.c_str());
			DEMO_PROF_END(5u);
		}
	}

	void render(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		// El display y la Copperlist se publicaron en el arranque; no se reinstalan por frame.
		eng::debug::probe_when_ready(g_eng_run_status, context.frame.frame_index);
	}
};

bool DemoGame::FramePass::draw_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&) {
	return game->draw_actors_pass(plan);
}
bool DemoGame::FramePass::after_actors(eng::graphics::FramePlan& plan, eng::Level&, Scene&,
				      eng::Span<const eng::graphics::DirtyRect>) {
	return game->after_actors_pass(plan);
}

} // namespace

int main() {
	SysBase = *reinterpret_cast<struct ExecBase**>(4UL);
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	DemoGame game {};
	eng::Engine engine {backend, game};
	// Sincronización por IRQ/VBlank: el bucle espera la señal del mini-SO
	// en vez de sondear VPOSR; el sondeo añadía overhead al frame.
	if (!backend.takeover_system()) return 0;
	engine.run_frames(0xffffu);
	return 0;
}
