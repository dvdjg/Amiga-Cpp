// ============================================================================
// L1-008 - Sombra 1bpp del Blitter contra la referencia CPU
// ============================================================================
//
// Sonda **on-target** de `eng::map::ShadowMaskLayer::paint`: aplica una máscara
// keep 1bpp con `LogicBlit` (minterm $C0) sobre un bitmap planar e interleaved,
// con recorte alineado y desplazado, y compara byte a byte contra `paint_cpu`.
// Es el oráculo portátil de la misma operación (AND de la máscara con el fondo).
//
// Verificación (`g_eng_run_status.detail`):
//
//   bit 0: planar, src_x=0: `paint` (Blitter) == `paint_cpu`
//   bit 1: planar, src_x=13: `paint_cpu` == oráculo bit a bit independiente
//   bit 2: interleaved, src_x=0: `paint` == `paint_cpu`
//   bit 3: interleaved, src_x=13: `paint_cpu` == oráculo
//   bit 4: `paint` rechaza src_x no alineado en ambos layouts
//
// `verify.sh` exige `detail == 0x1f`; si falla, el bit concreto localiza la
// ruta. La máscara y el fondo usan patrones no triviales para que un AND
// incorrecto, un módulo mal calculado o un shift sin guarda no pasen.
// ============================================================================

#include <eng/api/api.hpp>
#include <eng/debug/version.hpp>
#include <eng/graphics/bitmap_view.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/map/shadow_layer.hpp>
#include <eng/platform/amiga/backend.hpp>

#include <eng/platform/amiga/entry.hpp>

namespace {

using eng::s16;
using eng::u16;
using eng::u32;
using eng::u8;

constexpr u16 kWidth = 160u;
constexpr u16 kHeight = 120u;
constexpr u8 kPlanes = 4u;
constexpr u16 kRowBytes = kWidth / 8u; // 20 B por plano
constexpr u16 kMaskWidth = 192u;
constexpr u16 kMaskHeight = 152u;
constexpr u16 kMaskStride = kMaskWidth / 8u; // 24 B
constexpr u32 kPlaneBytes = u32(kRowBytes) * kHeight;
constexpr u32 kTargetBytes = kPlaneBytes * kPlanes;
constexpr u32 kMaskBytes = u32(kMaskStride) * kMaskHeight;

constexpr eng::debug::Version kVersion {1u, 0u};

enum : eng::u32 {
	kBootMemory = 0x00009801u,
	kBootResources = 0x00009802u,
	kBootPaint = 0x00009803u,
	kBootExecute = 0x00009804u,
};

struct ShadowMaskParityProbe {
	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		// Dos bitmaps de 9.600 B y la máscara de 3.648 B.
		if (!backend.configure_memory({64u * 1024u, 8u * 1024u, 8u * 1024u})) {
			eng::debug::mark_failed(g_eng_run_status, kBootMemory);
			return;
		}
		m_target = backend.memory_manager().chip().reserve<eng::PlaneTag>(kTargetBytes, 16u);
		m_reference = backend.memory_manager().chip().reserve<eng::PlaneTag>(kTargetBytes, 16u);
		m_mask = backend.memory_manager().chip().reserve<eng::MaskTag>(kMaskBytes, 16u);
		if (!m_target.valid() || !m_reference.valid() || !m_mask.valid()) {
			eng::debug::mark_failed(g_eng_run_status, kBootResources);
			return;
		}
		fill_mask();

		u32 detail = 0u;
		if (run_blit_case(backend, eng::graphics::PlaneLayout::Planar, 0u, 0u)) detail |= 1u << 0u;
		if (run_cpu_case(eng::graphics::PlaneLayout::Planar, 13u, 7u)) detail |= 1u << 1u;
		else detail |= (m_first_bad & 0xffffu) << 8u;
		if (run_blit_case(backend, eng::graphics::PlaneLayout::Interleaved, 0u, 0u)) detail |= 1u << 2u;
		if (run_cpu_case(eng::graphics::PlaneLayout::Interleaved, 13u, 7u)) detail |= 1u << 3u;
		else detail |= (m_first_bad & 0xffffu) << 16u;
		if (paint_rejects_unaligned(eng::graphics::PlaneLayout::Planar) &&
		    paint_rejects_unaligned(eng::graphics::PlaneLayout::Interleaved))
			detail |= 1u << 4u;
		m_detail = detail;
		eng::debug::mark_ready(g_eng_run_status, detail);
	}

	void update(eng::amiga::AmigaBackend&, eng::GameContext&) {}
	void render(eng::amiga::AmigaBackend&, eng::GameContext&) {}

	[[nodiscard]] u32 detail() const noexcept { return m_detail; }

private:
	void fill_mask() noexcept {
		const auto bytes = m_mask.view;
		for (u32 i = 0u; i < kMaskBytes; ++i) {
			// Patrón con palabras, filas y huecos distintos; no es una máscara
			// uniforme que pudiera ocultar un módulo mal calculado.
			bytes[i] = static_cast<u8>((i * 37u + (i >> 3u) * 13u + 0x5au) & 0xffu);
		}
	}

	void fill_bitmap(eng::Block<eng::PlaneTag, eng::MemoryKind::Chip>& block) noexcept {
		const auto bytes = block.view;
		for (u32 i = 0u; i < kTargetBytes; ++i) {
			bytes[i] = static_cast<u8>((i * 29u + (i >> 8u) * 7u + 0x3cu) & 0xffu);
		}
	}

	[[nodiscard]] const eng::graphics::BobTarget target_for(
		eng::Block<eng::PlaneTag, eng::MemoryKind::Chip>& block,
		eng::graphics::PlaneLayout layout) const noexcept {
		return eng::graphics::make_bob_target(block.mem_view(), kRowBytes, kHeight,
						      kPlanes, layout);
	}

	[[nodiscard]] const eng::map::ShadowMaskView mask_view() const noexcept {
		return eng::map::ShadowMaskView {m_mask.mem_view(), kMaskWidth,
						  kMaskHeight, kMaskStride};
	}

	[[nodiscard]] bool compare_bitmaps() noexcept {
		const auto got = m_target.view;
		const auto want = m_reference.view;
		for (u32 i = 0u; i < kTargetBytes; ++i) {
			if (got[i] != want[i]) {
				m_first_bad = i;
				return false;
			}
		}
		return true;
	}

	/// `paint` alineado contra `paint_cpu`: la ruta Blitter válida.
	[[nodiscard]] bool run_blit_case(eng::amiga::AmigaBackend& backend,
					 eng::graphics::PlaneLayout layout, s16 src_x,
					 s16 src_y) {
		fill_bitmap(m_target);
		fill_bitmap(m_reference);
		const eng::graphics::BobTarget target = target_for(m_target, layout);
		const eng::graphics::BobTarget reference = target_for(m_reference, layout);
		const eng::map::ShadowMaskView mask = mask_view();
		if (!mask.valid()) return false;

		m_plan.clear();
		m_plan.set_blit_budget_limits({4096u, 16384u, 16u, 32u});
		if (!eng::map::ShadowMaskLayer::paint(m_plan, target, mask, src_x, src_y)) {
			eng::debug::mark_failed(g_eng_run_status, kBootPaint);
			return false;
		}
		if (m_plan.blit_job_count() != 0u && !backend.execute_frame_plan(m_plan)) {
			eng::debug::mark_failed(g_eng_run_status, kBootExecute);
			return false;
		}
		if (!eng::map::ShadowMaskLayer::paint_cpu(reference, mask, src_x, src_y)) {
			return false;
		}
		return compare_bitmaps();
	}

	/// `paint_cpu` con recorte no alineado contra un oráculo bit a bit
	/// independiente: no comparte la aritmética de palabras de `paint_cpu`.
	[[nodiscard]] bool run_cpu_case(eng::graphics::PlaneLayout layout, s16 src_x,
					s16 src_y) {
		fill_bitmap(m_target);
		fill_bitmap(m_reference);
		const eng::graphics::BobTarget target = target_for(m_target, layout);
		const eng::graphics::BobTarget reference = target_for(m_reference, layout);
		const eng::map::ShadowMaskView mask = mask_view();
		if (!mask.valid()) return false;
		if (!eng::map::ShadowMaskLayer::paint_cpu(target, mask, src_x, src_y)) {
			return false;
		}
		apply_oracle(reference, mask, src_x, src_y);
		return compare_bitmaps();
	}

	/// La ruta Blitter rechaza un `src_x` no alineado: el barrel no extrae una
	/// ventana interior sin alterar la semántica del destino.
	[[nodiscard]] bool paint_rejects_unaligned(eng::graphics::PlaneLayout layout) {
		fill_bitmap(m_target);
		const eng::graphics::BobTarget target = target_for(m_target, layout);
		m_plan.clear();
		return !eng::map::ShadowMaskLayer::paint(m_plan, target, mask_view(), 13u, 7u);
	}

	/// Oráculo independiente: recorre píxel a píxel y limpia el bit de cada
	/// plano cuando la máscara keep vale 0.
	static void apply_oracle(const eng::graphics::BobTarget& target,
				 const eng::map::ShadowMaskView& mask, s16 src_x,
				 s16 src_y) noexcept {
		const u8* source = mask.bytes.data();
		const u32 row_step = target.bitmap_row_bytes();
		for (u8 p = 0u; p < target.plane_count; ++p) {
			u8* plane = target.plane_address(p).ptr();
			for (u16 y = 0u; y < target.height; ++y) {
				u8* row = plane + u32(y) * row_step;
				for (u16 x = 0u; x < target.width; ++x) {
					const u32 mx = u32(src_x + x);
					const u32 my = u32(src_y + y);
					const u8 byte = source[my * mask.stride() + (mx >> 3u)];
					const bool keep = ((byte >> (7u - (mx & 7u))) & 1u) != 0u;
					if (!keep) row[x >> 3u] &= static_cast<u8>(~(0x80u >> (x & 7u)));
				}
			}
		}
	}

	eng::Block<eng::PlaneTag, eng::MemoryKind::Chip> m_target {};
	eng::Block<eng::PlaneTag, eng::MemoryKind::Chip> m_reference {};
	eng::Block<eng::MaskTag, eng::MemoryKind::Chip> m_mask {};
	eng::graphics::FramePlan m_plan {};
	u32 m_first_bad = 0u;
	u32 m_detail = 0u;
};

ShadowMaskParityProbe g_game {};

} // namespace

int main() {
	eng::amiga::ensure_boot();
	eng::debug::reset(g_eng_run_status);
	eng::amiga::AmigaBackend backend {};
	backend.set_vblank_sleep(false);
	eng::Engine engine {backend, g_game};
	(void)eng::os::init(engine, 0u);
	engine.set_blit_service_enabled(false);
	engine.run_frames(0xffffu);
	return 0;
}
