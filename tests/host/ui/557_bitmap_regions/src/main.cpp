// ============================================================================
// Test HOST-557: Screen::bitmap con source_y / subrectangulo y blit plano.
// ============================================================================
// Valida sobre un CanvasPlayfield real de host:
//  - Screen::bitmap(source, dst, source_x, source_shift, source_y) copia una
//    ventana de source_y+dest.h filas de un asset (dst.h <= source.height);
//  - en interleaved con dst.h < source.height encola UN BlitJob CopyRect
//    (bitplane_count=1, height=dst.h*planes, modulos = row_bytes - words*2);
//  - los pixeles copiados coinciden con el origen y el resto queda intacto;
//  - dest.h == source.height conserva el camino multi-plano (bitplane_count=planes);
//  - dest.x/w no alineados, source_x no alineado o source_y fuera de rango -> false.
// Ejecucion: bash tools/run-host-tests.sh tests/host/ui/557_bitmap_regions
#include <cstdio>
#include <cstring>

#include <eng/api/screen.hpp>
#include <eng/field/canvas_playfield.hpp>
#include <eng/graphics/bob.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/memory/memory_manager.hpp>

namespace {

constexpr eng::u16 kW = 64u;
constexpr eng::u16 kH = 64u;
constexpr eng::u16 kSW = 64u;
constexpr eng::u16 kSH = 32u;
constexpr eng::u8 kPlanes = 2u;
constexpr eng::u16 kRowBytes = kW / 8u;
constexpr eng::u16 kSRowBytes = kSW / 8u;

alignas(16) eng::u8 g_chip[32u * 1024u] {};
alignas(16) eng::u8 g_src[kSRowBytes * kPlanes * kSH] {};

int failures = 0;
void check(bool ok, const char* msg) {
	if (!ok) {
		++failures;
		std::printf("  [FAIL] %s\n", msg);
	}
}

void set_bit(eng::u8* base, eng::u16 row_bytes, eng::u8 planes, eng::u16 x, eng::u16 y, eng::u8 value) {
	for (eng::u8 p = 0u; p < planes; ++p) {
		eng::u8& byte = base[(static_cast<eng::u32>(y) * planes + p) * row_bytes + (x >> 3u)];
		const eng::u8 mask = static_cast<eng::u8>(0x80u >> (x & 7u));
		if (((value >> p) & 1u) != 0u) byte = static_cast<eng::u8>(byte | mask);
		else byte = static_cast<eng::u8>(byte & static_cast<eng::u8>(~mask));
	}
}

eng::u8 get_bit(const eng::u8* base, eng::u16 row_bytes, eng::u8 planes, eng::u16 x, eng::u16 y) {
	eng::u8 v = 0u;
	for (eng::u8 p = 0u; p < planes; ++p) {
		const eng::u8 byte = base[(static_cast<eng::u32>(y) * planes + p) * row_bytes + (x >> 3u)];
		if ((byte & static_cast<eng::u8>(0x80u >> (x & 7u))) != 0u) v = static_cast<eng::u8>(v | (1u << p));
	}
	return v;
}

void apply_flat_copy(const eng::graphics::BlitJob& job) {
	const eng::u8* s = reinterpret_cast<const eng::u8*>(job.source.words());
	eng::u8* d = reinterpret_cast<eng::u8*>(job.destination.words());
	const eng::u32 bytes = static_cast<eng::u32>(job.words_per_row) * 2u;
	for (eng::u16 row = 0u; row < job.height; ++row) {
		std::memcpy(d, s, bytes);
		s += static_cast<eng::s32>(bytes) + job.source_modulo_bytes;
		d += static_cast<eng::s32>(bytes) + job.destination_modulo_bytes;
	}
}

} // namespace

int main() {
	for (eng::u16 y = 0u; y < kSH; ++y) {
		for (eng::u16 x = 0u; x < kSW; ++x) {
			const eng::u8 v = static_cast<eng::u8>((x / 7u + y * 3u) & 3u);
			set_bit(g_src, kSRowBytes, kPlanes, x, y, v);
		}
	}
	eng::MemoryManager mem;
	check(mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 8u, 16u), "memoria host");
	eng::playfield::CanvasPlayfield pf;
	eng::playfield::CanvasPlayfield::Config cfg {};
	cfg.width = kW;
	cfg.height = kH;
	cfg.planes = kPlanes;
	check(pf.begin(mem, cfg), "canvas host");
	const eng::graphics::BobTarget bt = eng::graphics::make_bob_target(
		pf.bitmap().chip_planes(), pf.bitmap().row_bytes(), pf.bitmap().height(),
		pf.bitmap().planes(), eng::graphics::BobLayout::Interleaved);
	eng::playfield::Surface surface {pf, eng::playfield::SurfaceRect {0, 0, kW, kH}};
	eng::graphics::FramePlan plan;
	eng::playfield::DrawTarget dt {surface, {}, &plan, bt};
	eng::Screen screen {dt};

	eng::ChipView<eng::PlaneTag> src_chip {eng::Address<eng::MemoryKind::Chip>::from_storage(g_src), sizeof(g_src)};
	const auto src = eng::graphics::planar_bitmap_view(src_chip, kSW, kSH, kPlanes,
							   eng::graphics::PlaneLayout::Interleaved);

	// 1) Subrectangulo con source_y=5, destino 32x16 en (16,8): camino plano de 1 job.
	check(!screen.bitmap(src, eng::Box {16, 8, 32u, 16u}, 0u, 0u, 20u), "source_y fuera de rango rechazado");
	check(!screen.bitmap(src, eng::Box {17, 8, 32u, 16u}), "dest.x no alineado rechazado");
	check(!screen.bitmap(src, eng::Box {16, 8, 24u, 16u}), "dest.w no multiplo de 16 rechazado");
	check(screen.bitmap(src, eng::Box {16, 8, 32u, 16u}, 0u, 0u, 5u), "subrectangulo aceptado");
	check(plan.blit_job_count() == 1u, "un solo job CopyRect para el subrectangulo");
	const auto& flat = plan.blit_job(0u);
	check(flat.kind == eng::graphics::BlitJobKind::CopyRect, "job CopyRect");
	check(flat.bitplane_count == 1u, "blit plano: bitplane_count 1");
	check(flat.height == 32u, "blit plano: altura h*planes (16*2)");
	check(flat.words_per_row == 2u, "blit plano: 32 px = 2 palabras");
	check(flat.source_modulo_bytes == 4, "blit plano: modulo origen row_bytes - words*2");
	check(flat.destination_modulo_bytes == 4, "blit plano: modulo destino");
	check(reinterpret_cast<const eng::u8*>(flat.source.words()) - g_src == 5 * (kSRowBytes * kPlanes),
	      "origen desplazado source_y * row_stride*planes");
	apply_flat_copy(flat);

	const eng::u8* dst_bytes = pf.bitmap().bytes().data();
	bool region_ok = true;
	bool outside_ok = true;
	for (eng::u16 y = 0u; y < kH; ++y) {
		for (eng::u16 x = 0u; x < kW; ++x) {
			const eng::u8 got = get_bit(dst_bytes, kRowBytes, kPlanes, x, y);
			if (x >= 16u && x < 48u && y >= 8u && y < 24u) {
				const eng::u8 want = get_bit(g_src, kSRowBytes, kPlanes,
							     static_cast<eng::u16>(x - 16u),
							     static_cast<eng::u16>(y - 8u + 5u));
				if (got != want) region_ok = false;
			} else if (got != 0u) {
				outside_ok = false;
			}
		}
	}
	check(region_ok, "pixeles copiados coinciden con source_y+5");
	check(outside_ok, "pixeles fuera del destino intactos");

	// 2) Copia de altura completa conserva el camino multi-plano (compatibilidad).
	plan.clear();
	check(screen.bitmap(src, eng::Box {0, 0, 64u, 32u}), "copia completa aceptada");
	check(plan.blit_job_count() == 1u, "un job CopyRect para copia completa");
	const auto& multi = plan.blit_job(0u);
	check(multi.bitplane_count == kPlanes && multi.height == kSH,
	      "altura completa: bitplane_count=planes y height=source.height");

	if (failures == 0) {
		std::printf("OK: Screen::bitmap source_y/subrectangulo y blit plano validados.\n");
	}
	return failures == 0 ? 0 : 1;
}
