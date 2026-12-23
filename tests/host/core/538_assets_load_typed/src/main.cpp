// ============================================================================
// Test HOST-538: carga tipada de assets de juego (`Assets::load<T>`).
// ============================================================================
//
// Cubre los cuatro tipos de dominio del manifiesto (J1):
//   - `AudioSample` (`add_sample`/`load<AudioSample>`): exige longitud múltiplo de 4 y
//     entrega la vista de bytes del Chip con el contenido copiado;
//   - `Sprite` (`add_sprite`/`load<Sprite>`): conserva la geometría y la hoja;
//   - `MusicModule` (`add<MusicTag>`/`load<MusicModule>`): bytes del módulo;
//   - `TilemapView` (`add_tilemap`/`load<TilemapView>`): banco/mapa/paleta.
// También comprueba rechazo de muestra desalineada, geometría de sprite inválida y
// nombre inexistente (vista vacía / objeto no válido).

#include <cstdio>

#include <eng/api/assets.hpp>
#include <eng/core/types/types.hpp>

namespace {

int g_fail = 0;

#define CHECK(cond)                                                       \
	do {                                                                  \
		if (!(cond)) {                                                     \
			std::printf("  [FAIL] %s (linea %d)\n", #cond, __LINE__);      \
			++g_fail;                                                      \
		}                                                                 \
	} while (0)

alignas(16) eng::u8 g_chip[32u * 1024u];
const eng::u8 g_sample[8] {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const eng::u8 g_sprite[64] {};
const eng::u8 g_module[12] {'P', '6', '1', 'A', 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const eng::u16 g_bank[4] {1u, 2u, 3u, 4u};
const eng::u16 g_tiles[4] {2u, 3u, 0u, 1u};
const eng::u16 g_palette[4] {0x000u, 0x123u, 0x456u, 0x789u};

} // namespace

int main() {
	eng::MemoryManager memory {};
	CHECK(memory.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u));
	eng::Assets assets {};
	assets.bind(memory);

	// --- AudioSample ---------------------------------------------------------------
	CHECK(assets.add_sample("jump", g_sample, 8u));
	CHECK(!assets.add_sample("bad", g_sample, 6u)); // no múltiplo de 4
	CHECK(!assets.add_sample("jump", g_sample, 8u)); // duplicado
	const eng::AudioSample sample = assets.load<eng::AudioSample>("jump");
	CHECK(sample.raw().size() == 8u);
	CHECK(sample.raw().data() != nullptr && sample.raw()[0] == 1u && sample.raw()[7] == 8u);
	CHECK(assets.load<eng::AudioSample>("missing").raw().empty());

	// --- Sprite --------------------------------------------------------------------
	eng::graphics::Bob desc {};
	desc.width = 16u;
	desc.height = 16u;
	desc.planes = 2u;
	desc.frame_count = 2u;
	desc.frame_stride = 64u;
	desc.layout = eng::graphics::BobLayout::Interleaved;
	CHECK(assets.add_sprite("hero", g_sprite, 64u, desc));
	eng::graphics::Bob bad_desc = desc;
	bad_desc.width = 0u;
	CHECK(!assets.add_sprite("badhero", g_sprite, 64u, bad_desc));
	const eng::graphics::Sprite sprite = assets.load<eng::graphics::Sprite>("hero");
	CHECK(sprite.valid());
	CHECK(sprite.width() == 16u && sprite.height() == 16u && sprite.planes() == 2u);
	CHECK(sprite.frames() == 2u && sprite.sheet_bytes() == 64u);
	CHECK(sprite.bob().sheet.data() == reinterpret_cast<const eng::u8*>(g_sprite) ||
	      sprite.bob().sheet.size() == 64u);
	CHECK(!assets.load<eng::graphics::Sprite>("missing").valid());

	// --- MusicModule ---------------------------------------------------------------
	CHECK(assets.template add<eng::MusicTag>("theme", g_module, sizeof(g_module)));
	const eng::audio::MusicModule module = assets.load<eng::audio::MusicModule>("theme");
	CHECK(module.data.size() == sizeof(g_module));
	CHECK(module.data.data() != nullptr && module.data[0] == 'P' && module.data[3] == 'A');
	CHECK(assets.load<eng::audio::MusicModule>("missing").data.empty());

	// --- TilemapView ---------------------------------------------------------------
	const eng::PaletteWords palette {g_palette, 4u};
	CHECK(assets.add_tilemap("level", g_bank, 4u, 2u, g_tiles, 2u, 2u, palette));
	const eng::playfield::TilemapView map = assets.load<eng::playfield::TilemapView>("level");
	CHECK(map.valid());
	CHECK(map.cols == 2u && map.rows == 2u && map.bank_stride_words == 2u);
	CHECK(map.bank[0] == 1u && map.bank[3] == 4u);
	CHECK(map.tile_at(1u, 1u) == 1u);
	CHECK(!assets.load<eng::playfield::TilemapView>("missing").valid());

	if (g_fail == 0) {
		std::printf("HOST-538 assets_load_typed: OK\n");
		return 0;
	}
	std::printf("HOST-538 assets_load_typed: %d fallos\n", g_fail);
	return 1;
}
