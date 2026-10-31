// ============================================================================
// Test HOST-512: `playfield::PaletteStripScroll`
// ============================================================================
//
// Valida el módulo que extrae el fondo DPF de tiras de la demo 212:
//
//   A) `begin` reserva dos bloques y deja una lista válida en cada uno.
//   B) `frame(scroll)` parchea la lista INACTIVA (COP2LC, punteros y WAIT de la
//      ventana visible) y publica el bloque con `install_copper_list`.
//   C) Invariante de doble buffer: el bloque que deja de estar activo conserva
//      los valores del frame anterior; el nuevo activo tiene los del scroll nuevo.
//   D) Rechazo de scroll fuera de rango.
//   E) `window_height` runtime: 2 y 3 sobre 4 líneas; una ventana de 0 se rechaza.
//
// Ejecución:
//   bash tools/run-host-tests.sh tests/host/field/512_palette_strip_scroll
#include <cstdio>

#include <eng/core/types/types.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/field/palette_strip_scroll.hpp>
#include <eng/graphics/composition/limits.hpp>
#include <eng/memory/memory_manager.hpp>

namespace {

using eng::MemoryKind;
using eng::MemoryManager;
using eng::u16;
using eng::u32;
using eng::u8;

constexpr u16 kLines = 4u;
constexpr u16 kWindow = 2u;
constexpr u8 kBaseMoves = 1u;
constexpr u8 kStripMoves = 2u;
using Scroll = eng::playfield::PaletteStripScroll<kLines, kBaseMoves, kStripMoves>;

struct MockBackend {
	eng::ChipView<eng::CopperTag> taken {};
	eng::ChipView<eng::CopperTag> installed {};
	unsigned installs = 0;
	void takeover_display(eng::ChipView<eng::CopperTag> words) { taken = words; }
	void install_copper_list(eng::ChipView<eng::CopperTag> words) {
		installed = words;
		++installs;
	}
};

alignas(16) eng::u8 g_chip[64u * 1024u];
alignas(16) eng::u8 g_image[static_cast<u32>(kLines) * 4u];

/// Pares (índice COLOR, valor) por línea: 1 base + 2 tiras. El valor lleva la
/// línea en los bits bajos para comprobar que cada entrada usa su fila.
constexpr u16 kMoves[kLines * (kBaseMoves + kStripMoves) * 2u] = {
	9u, 0x100u, 10u, 0x200u, 11u, 0x300u,
	9u, 0x101u, 10u, 0x201u, 11u, 0x301u,
	9u, 0x102u, 10u, 0x202u, 11u, 0x302u,
	9u, 0x103u, 10u, 0x203u, 11u, 0x303u,
};

constexpr u16 kPalette[4] = {0x000u, 0x111u, 0x222u, 0x333u};

/// Valor del MOVE de `reg` en la lista (0xffff si no aparece).
u16 value_of(const u16* words, u16 count, u16 reg) {
	for (u16 i = 0u; i + 1u < count; i += 2u) {
		const u16 w0 = words[i];
		if (w0 == 0xffffu) break;
		if ((w0 & 1u) != 0u) continue;
		if (w0 == reg) return words[i + 1u];
	}
	return 0xffffu;
}

/// Índice de la primera palabra de la entrada 0 para la línea `first_value`
/// (reg 0x192, valor 0x100+scroll). Devuelve 0xffff si no se encuentra.
u16 entry0_word(const u16* words, u16 count, u16 first_value) {
	for (u16 i = 0u; i + 1u < count; i += 2u) {
		if (words[i] == 0x0192u && words[i + 1u] == first_value) return i;
	}
	return 0xffffu;
}

bool check_entry(const u16* words, u16 entry, u16 rel, u16 line) {
	const u16 w = static_cast<u16>(entry + rel * Scroll::kEntryWords);
	const u16 base = static_cast<u16>(0x100u + line);
	if (words[w] != 0x0192u || words[w + 1u] != base) return false;
	if (words[w + 4u] != 0x0194u || words[w + 5u] != static_cast<u16>(0x200u + line)) return false;
	if (words[w + 6u] != 0x0196u || words[w + 7u] != static_cast<u16>(0x300u + line)) return false;
	return true;
}

} // namespace

int main() {
	MemoryManager mem;
	if (!mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u)) {
		std::printf("[FAIL] MemoryManager::configure\n");
		return 1;
	}
	const eng::ChipView<eng::PlaneTag> image {
		eng::Address<MemoryKind::Chip>::from_storage(g_image), sizeof(g_image)};

	Scroll::Config cfg {};
	cfg.bplcon0 = eng::graphics::composition::bplcon0_for(
		eng::graphics::composition::SceneMode::Standard, 2u);
	cfg.dmacon = static_cast<u16>(eng::copper::DmaSetClear | eng::copper::DmaMaster |
				      eng::copper::DmaCopper | eng::copper::DmaBitplane);
	cfg.bpl1mod = 2u;
	cfg.bpl2mod = 2u;
	cfg.planes = 2u;
	cfg.bytes_per_row = 2u;
	cfg.row_bytes = 4u;
	cfg.window_height = kWindow;
	cfg.palette = eng::PaletteWords {kPalette, 4u};

	Scroll scroll;
	if (!scroll.begin(mem, cfg, image,
			  eng::Span<const u16> {kMoves, sizeof(kMoves) / sizeof(kMoves[0])})) {
		std::printf("[FAIL] begin\n");
		return 1;
	}
	if (!scroll.ok() || scroll.image_height() != kLines ||
	    scroll.window_height() != kWindow || scroll.max_scroll() != kLines - kWindow) {
		std::printf("[FAIL] constantes/estado de begin\n");
		return 1;
	}
	const u32 per_block = (Scroll::kCopperBytes + 15u) & ~15u;
	if (mem.chip().used_bytes() != 2u * per_block) {
		std::printf("[FAIL] begin no reservo exactamente dos bloques (%u, esperado %u)\n",
			    static_cast<unsigned>(mem.chip().used_bytes()),
			    static_cast<unsigned>(2u * per_block));
		return 1;
	}

	// La altura visible es runtime: el mismo tipo sirve para otra ventana sin
	// recompilar (la demo usa 212; el test cubre 2 y 3 sobre 4 líneas).
	Scroll scroll3;
	Scroll::Config cfg3 = cfg;
	cfg3.window_height = 3u;
	if (!scroll3.begin(mem, cfg3, image,
			   eng::Span<const u16> {kMoves, sizeof(kMoves) / sizeof(kMoves[0])})) {
		std::printf("[FAIL] begin con window_height=3\n");
		return 1;
	}
	if (scroll3.window_height() != 3u || scroll3.max_scroll() != 1u) {
		std::printf("[FAIL] window_height/max_scroll runtime\n");
		return 1;
	}
	MockBackend backend3;
	if (!scroll3.frame(backend3, 0u) || !scroll3.frame(backend3, 1u) ||
	    scroll3.frame(backend3, 2u)) {
		std::printf("[FAIL] frame con window_height=3\n");
		return 1;
	}
	// Una ventana vacía se rechaza antes de reservar.
	Scroll empty;
	Scroll::Config cfg0 = cfg;
	cfg0.window_height = 0u;
	if (empty.begin(mem, cfg0, image,
			eng::Span<const u16> {kMoves, sizeof(kMoves) / sizeof(kMoves[0])})) {
		std::printf("[FAIL] begin acepto window_height=0\n");
		return 1;
	}

	MockBackend backend;
	scroll.takeover(backend);
	if (backend.taken.empty()) {
		std::printf("[FAIL] takeover no publico lista\n");
		return 1;
	}
	const u16* block0 = nullptr;
	u16 block0_words = 0u;

	// Frame 0: ventana [0,2); COP2LC -> entrada 0; WAIT 44/45; punteros fila 0.
	if (!scroll.frame(backend, 0u) || backend.installs != 1u) {
		std::printf("[FAIL] frame(0)\n");
		return 1;
	}
	block0 = reinterpret_cast<const u16*>(backend.installed.data());
	block0_words = static_cast<u16>(backend.installed.size() / 2u);
	{
		const u16* w = reinterpret_cast<const u16*>(scroll.active_view().data());
		const u16 count = static_cast<u16>(scroll.active_view().size() / 2u);
		const u16 e0 = entry0_word(w, count, 0x100u);
		if (e0 == 0xffffu) {
			std::printf("[FAIL] no encuentro la entrada 0\n");
			return 1;
		}
		if (!check_entry(w, e0, 0u, 0u) || !check_entry(w, e0, 1u, 1u)) {
			std::printf("[FAIL] MOVEs de tira por linea\n");
			return 1;
		}
		const u32 cop2 = (static_cast<u32>(value_of(w, count, 0x0084u)) << 16u) |
				 value_of(w, count, 0x0086u);
		const u32 expected = scroll.active_view().address(0).value + e0 * 2u;
		if (cop2 != expected) {
			std::printf("[FAIL] COP2LC=%08x esperado=%08x\n",
				    static_cast<unsigned>(cop2), static_cast<unsigned>(expected));
			return 1;
		}
		if (w[e0 + 2u] != 0x2c39u || w[e0 + 8u] != 0x2ce1u) {
			std::printf("[FAIL] WAIT de la linea 0 no parcheadas\n");
			return 1;
		}
		if (w[e0 + Scroll::kEntryWords + 2u] != 0x2d39u ||
		    w[e0 + Scroll::kEntryWords + 8u] != 0x2de1u) {
			std::printf("[FAIL] WAIT de la linea 1 no parcheadas\n");
			return 1;
		}
	}

	// Frame 2: ventana [2,4); el bloque anterior (0) queda intacto.
	if (!scroll.frame(backend, 2u) || backend.installs != 2u) {
		std::printf("[FAIL] frame(2)\n");
		return 1;
	}
	{
		const u16* w = reinterpret_cast<const u16*>(scroll.active_view().data());
		const u16 count = static_cast<u16>(scroll.active_view().size() / 2u);
		const u16 e0 = entry0_word(w, count, 0x102u);
		if (e0 == 0xffffu || !check_entry(w, e0, 0u, 2u) ||
		    !check_entry(w, e0, 1u, 3u)) {
			std::printf("[FAIL] frame(2) no usa las lineas 2/3\n");
			return 1;
		}
		const u32 cop2 = (static_cast<u32>(value_of(w, count, 0x0084u)) << 16u) |
				 value_of(w, count, 0x0086u);
		const u32 expected = scroll.active_view().address(0).value + e0 * 2u;
		if (cop2 != expected) {
			std::printf("[FAIL] COP2LC de frame(2)\n");
			return 1;
		}
	}
	// El bloque 0 (instalado en el frame anterior) no se ha reescrito: su
	// entrada 0 sigue con la ventana 0.
	{
		const u16 e0 = entry0_word(block0, block0_words, 0x100u);
		if (e0 == 0xffffu || !check_entry(block0, e0, 0u, 0u) ||
		    block0[e0 + 2u] != 0x2c39u) {
			std::printf("[FAIL] el bloque inactivo se modifico (carrera)\n");
			return 1;
		}
	}

	// Scroll fuera de rango.
	if (scroll.frame(backend, static_cast<u16>(kLines - kWindow + 1u))) {
		std::printf("[FAIL] frame acepto scroll fuera de rango\n");
		return 1;
	}
	if (backend.installs != 2u) {
		std::printf("[FAIL] frame invalido instalo una lista\n");
		return 1;
	}

	std::printf("[OK] HOST-512 PaletteStripScroll: doble buffer, ventana runtime, COP2LC, punteros, WAIT y rechazo\n");
	return 0;
}
