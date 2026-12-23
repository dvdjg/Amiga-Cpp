// ============================================================================
// Test HOST-536: HUD incremental (`eng/hud/strip.hpp`, `HudTextRow` + `clear` rapido).
// ============================================================================
//
// Verifica el camino de actualizacion en caliente del HUD:
//   - `HudStrip::clear()` limpia por escritura directa del lienzo (mismo fondo en las
//     cuatro esquinas y en todos los planos, tambien con 4 planos/color no cero);
//   - `HudTextRow<N>::paint` repinta SOLO las celdas de 16 px cuyo par de glifos cambio:
//     una marca centinela en una celda no tocada sobrevive a `paint`, y al cambiar un
//     digito solo cambia su celda;
//   - texto identico no escribe nada; `x` no alineada a 16 devuelve `false` sin avanzar;
//   - `reset()` fuerza repintado completo.
//
//   bash tools/run-host-tests.sh tests/host/ui/536_hud_delta

#include <cstdio>
#include <cstring>

#include <eng/hud/strip.hpp>
#include <eng/memory/memory_manager.hpp>

namespace {

int g_fail = 0;

#define CHECK(cond)                                                       \
	do {                                                                  \
		if (!(cond)) {                                                     \
			std::printf("  [FAIL] %s (linea %d)\n", #cond, __LINE__);      \
			++g_fail;                                                      \
		}                                                                 \
	} while (0)

constexpr eng::u16 kW = 320u;
constexpr eng::u16 kH = 48u;
constexpr eng::u16 kRowBytes = static_cast<eng::u16>((kW / 8u) & ~1u); // 40 B

alignas(16) eng::u8 g_chip[64u * 1024u];

/// Pixel del lienzo interleaved con `planes` planos (`planeline = y*planes + p`).
eng::u8 pixel(const eng::u8* base, eng::u16 row_bytes, eng::u8 planes, eng::s16 x, eng::s16 y) {
	eng::u8 c = 0u;
	for (eng::u8 p = 0u; p < planes; ++p) {
		const eng::u16* w = reinterpret_cast<const eng::u16*>(
			base + (static_cast<eng::u32>(y) * planes + p) * row_bytes +
			static_cast<eng::u32>(x / 16) * 2u);
		const eng::u8 bit = static_cast<eng::u8>((*w >> (15u - (x & 15))) & 1u);
		c = static_cast<eng::u8>(c | static_cast<eng::u8>(bit << p));
	}
	return c;
}

eng::u16* word_at(eng::u8* base, eng::u16 row_bytes, eng::u8 planes, eng::s16 x, eng::s16 y, eng::u8 p) {
	return reinterpret_cast<eng::u16*>(
		base + (static_cast<eng::u32>(y) * planes + p) * row_bytes +
		static_cast<eng::u32>(x / 16) * 2u);
}

/// Limpieza directa: 4 planos, fondo 9, esquinas y centro con el color de fondo.
void test_fast_clear(eng::MemoryManager& mem) {
	eng::hud::HudStrip strip;
	eng::hud::HudStripConfig cfg {};
	cfg.width = kW;
	cfg.height = kH;
	cfg.planes = 4u;
	cfg.background = 9u;
	auto block = mem.chip().reserve<eng::PlaneTag>(static_cast<eng::u32>(kRowBytes) * 4u * kH, 16u);
	CHECK(block.valid());
	CHECK(strip.bind(block, cfg));
	// Ensucia el lienzo con una op y comprueba que `clear` la borra por completo.
	eng::hud::HudDrawOp fill {};
	fill.kind = eng::hud::HudOpKind::Fill;
	fill.box = eng::Box {0, 0, kW, kH};
	fill.color = 2u;
	CHECK(strip.apply(eng::Span<const eng::hud::HudDrawOp> {&fill, 1u}) == 1u);
	CHECK(pixel(block.data(), kRowBytes, 4u, 100, 20) == 2u);
	strip.clear();
	CHECK(pixel(block.data(), kRowBytes, 4u, 0, 0) == 9u);
	CHECK(pixel(block.data(), kRowBytes, 4u, 319, 0) == 9u);
	CHECK(pixel(block.data(), kRowBytes, 4u, 0, 47) == 9u);
	CHECK(pixel(block.data(), kRowBytes, 4u, 319, 47) == 9u);
	CHECK(pixel(block.data(), kRowBytes, 4u, 160, 24) == 9u);
}

/// Fila incremental: celdas de 16 px solo se tocan si cambia su par de glifos.
void test_text_row(eng::MemoryManager& mem) {
	eng::hud::HudStrip strip;
	eng::hud::HudStripConfig cfg {};
	cfg.width = kW;
	cfg.height = kH;
	cfg.planes = 2u;
	cfg.background = 0u;
	auto block = mem.chip().reserve<eng::PlaneTag>(static_cast<eng::u32>(kRowBytes) * 2u * kH, 16u);
	CHECK(block.valid());
	CHECK(strip.bind(block, cfg));
	strip.clear();

	eng::hud::HudTextRow<8u> row(16, 8, 3u);
	CHECK(row.x() == 16 && row.y() == 8 && row.color() == 3u);
	CHECK(row.paint(strip, "AB00"));
	eng::u16 painted0 = 0u;
	for (eng::s16 x = 16; x < 48; ++x) {
		for (eng::s16 y = 8; y < 16; ++y) {
			if (pixel(block.data(), kRowBytes, 2u, x, y) == 3u) ++painted0;
		}
	}
	CHECK(painted0 > 0u);

	// Texto identico: no escribe nada (centinela en la 2.a celda intacto).
	eng::u16* guard = word_at(block.data(), kRowBytes, 2u, 32, 12, 0u);
	*guard = 0x0000u;
	const eng::u16 before_same = *guard;
	CHECK(row.paint(strip, "AB00"));
	CHECK(*guard == before_same);

	// Cambia solo la 2.a celda ("00" -> "01", x=32..47): la 1.a celda (x=16..31) no se toca.
	eng::u16* first_cell = word_at(block.data(), kRowBytes, 2u, 16, 9, 0u);
	*first_cell = 0x0000u; // centinela en celda 0
	const eng::u16 keep = *first_cell;
	CHECK(row.paint(strip, "AB01"));
	CHECK(*word_at(block.data(), kRowBytes, 2u, 16, 9, 0u) == keep);
	// La celda 1 cambio: ya no es todo ceros (el glifo '1' pinta bits).
	eng::u16 changed1 = 0u;
	for (eng::s16 y = 8; y < 16; ++y) {
		changed1 = static_cast<eng::u16>(changed1 |
			*word_at(block.data(), kRowBytes, 2u, 32, y, 0u) |
			*word_at(block.data(), kRowBytes, 2u, 32, y, 1u));
	}
	CHECK(changed1 != 0u);

	// x no alineada a 16: rechazo controlado, no avanza el estado ni escribe.
	eng::hud::HudTextRow<8u> bad(8, 8, 3u);
	CHECK(!bad.paint(strip, "AB"));
	CHECK(!bad.paint(strip, "AB"));

	// reset() repinta todas las celdas (el centinela de la 1.a celda se pisa).
	CHECK(*word_at(block.data(), kRowBytes, 2u, 16, 9, 0u) == 0u);
	row.reset();
	*word_at(block.data(), kRowBytes, 2u, 16, 9, 0u) = 0xffffu; // centinela
	CHECK(row.paint(strip, "AB01"));
	CHECK(*word_at(block.data(), kRowBytes, 2u, 16, 9, 0u) != 0xffffu);
}

} // namespace

int main() {
	eng::MemoryManager mem;
	mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u);
	test_fast_clear(mem);
	test_text_row(mem);
	if (g_fail == 0) {
		std::printf("HOST-536 hud_delta: OK\n");
		return 0;
	}
	std::printf("HOST-536 hud_delta: %d fallos\n", g_fail);
	return 1;
}
