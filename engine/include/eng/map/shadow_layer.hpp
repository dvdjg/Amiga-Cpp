#pragma once

/// \file shadow_layer.hpp
/// **Sombra 1bpp sobre bitplanes** (`eng::map::ShadowMaskLayer`): aplica una
/// máscara de píxeles una sola vez al bitmap destino con `LogicBlit` y minterm
/// `$C0` (`D = A & D`). La máscara debe llegar **invertida** respecto a la
/// sombra: 1 fuera de la sombra y 0 dentro; así conserva el fondo y deja a cero
/// los planos dentro de la silueta (sombra negra).
///
/// Es la materialización runtime de `render.shadow_mode=bitplane` para mapas
/// cuya cámara/ring ya está fijada. No posee la máscara ni el destino: ambos
/// deben sobrevivir a la llamada. Una máscara por frame no es necesaria; el
/// llamador la aplica tras el fill y antes de instalar la Copperlist.

#include <eng/core/data/byte_order.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/bitmap_view.hpp>
#include <eng/graphics/bob.hpp>
#include <eng/graphics/blit_job.hpp>
#include <eng/graphics/frame_plan.hpp>

namespace eng::map {

/// Vista de una máscara 1bpp **keep** (1 = conservar, 0 = sombra).
struct ShadowMaskView {
	eng::ChipView<eng::MaskTag> bytes {}; ///< filas empaquetadas, 1 bit/píxel.
	u16 width = 0u;  ///< ancho en píxeles; debe ser múltiplo de 16.
	u16 height = 0u; ///< alto en píxeles.
	u16 row_bytes = 0u; ///< bytes por fila; 0 = width/8.

	/// Bytes por fila de la máscara.
	/// \return `row_bytes` o `width/8` si no se declar?.
	[[nodiscard]] constexpr u16 stride() const noexcept {
		return row_bytes != 0u ? row_bytes : u16(width / 8u);
	}
	/// `true` si la máscara cubre `height` filas completas.
	[[nodiscard]] constexpr bool valid() const noexcept {
		if (bytes.empty() || width == 0u || (width & 15u) != 0u || height == 0u) return false;
		const u32 bytes_needed = u32(stride()) * height;
		return bytes.size() >= bytes_needed;
	}
};

/// Vía con la que se materializó una máscara de sombra (telemetría).
enum class ShadowMaskRoute : u8 {
	None = 0,    ///< sin máscara ligada.
	Cpu = 1,     ///< `paint_cpu` (admite cualquier recorte).
	Blitter = 2, ///< `paint` alineado a 16 px.
	EhbHalfBright = 3, ///< OR de la máscara en el plano 5 de EHB.
};

/// Aplica una `ShadowMaskView` a un `BobTarget` planar o interleaved.
class ShadowMaskLayer {
public:
	/// Aplica la máscara completa al destino. Debe llamarse una vez por frame
	/// base (o una vez si el bitmap es estático), no por cada objeto.
	///
	/// La ruta Blitter exige `src_x` alineado a 16 px: el barrel shifter solo
	/// desplaza a la derecha y no puede extraer una ventana que empiece en un
	/// píxel interior sin cambiar la semántica del destino. Para un recorte
	/// arbitrario, usar `paint_cpu`.
	/// \param plan plan donde se encolan los blits.
	/// \param target bitmap destino ya pintado con el fondo.
	/// \param mask máscara keep; debe cubrir al menos la ventana solicitada.
	/// \param src_x columna de la máscara (múltiplo de 16).
	/// \param src_y fila superior de la máscara.
	/// \return `false` si la geometría no coincide, `src_x` no está alineado o
	///         el plan rechaza un job.
	[[nodiscard]] static bool paint(graphics::FramePlan& plan,
					const graphics::BobTarget& target,
					const ShadowMaskView& mask,
					s16 src_x = 0, s16 src_y = 0) noexcept {
		if (!target.valid() || !mask.valid() || src_x < 0 || src_y < 0 ||
		    (src_x & 15) != 0 ||
		    target.width == 0u || target.height == 0u || (target.width & 15u) != 0u ||
		    src_x + target.width > mask.width || src_y + target.height > mask.height ||
		    target.plane_count == 0u) {
			return false;
		}
		const u16 words = u16(target.width / 16u);
		const u16 mask_words = u16(mask.stride() / 2u);
		const u32 source_offset = u32(src_y) * mask.stride() + u32(src_x & ~15) / 8u;
		if (words == 0u) return false;
		const u32 target_row_step = target.interleaved()
			? u32(target.row_bytes) * target.plane_count
			: target.row_bytes;
		for (u8 p = 0u; p < target.plane_count; ++p) {
			graphics::BlitJob& job = plan.begin_blit_job(graphics::BlitJobKind::LogicBlit);
			job.source = graphics::BlitPtr {mask.bytes, s32(source_offset)};
			job.destination = graphics::BlitPtr {target.plane_address(p)};
			job.words_per_row = words;
			job.height = target.height;
			job.source_words_per_row = mask_words;
			job.source_modulo_bytes = s16((s32(mask_words) - s32(words)) * 2);
			job.destination_modulo_bytes = graphics::mod16(
				s32(target_row_step) - s32(words) * 2);
			job.bitplane_count = 1u;
			job.source_shift = u8(src_x & 15);
			job.source_plane_stride_bytes = mask.stride();
			job.destination_plane_stride_bytes = target.plane_pointer_step();
			job.interleaved = false;
			job.minterm = 0xc0u; // D = A & D: conserva fuera de la sombra y limpia dentro.
			job.descending = false;
			if (!plan.commit_blit_job()) return false;
		}
		return true;
	}

	/// Aplica la misma máscara por CPU, escribiendo directamente en los planos
	/// del destino. Es una ruta de arranque para mapas estáticos o cuando el
	/// backend no ofrece `LogicBlit`; solo se ejecuta una vez.
	/// \param target bitmap destino ya pintado.
	/// \param mask máscara keep 1bpp.
	/// \param src_x columna de la máscara.
	/// \param src_y fila superior de la máscara.
	/// \return `false` si la geometría no es válida.
	/// Aplica la sombra como half-bright EHB: activa el plano 5 en la silueta.
	/// La máscara conserva la semántica keep (1 fuera, 0 dentro); el Blitter
	/// usa `D = ~A | D` y solo escribe el plano 5. Exige 6 planos y `src_x`
	/// alineado a 16 px.
	[[nodiscard]] static bool paint_ehb_halfbright(graphics::FramePlan& plan,
						       const graphics::BobTarget& target,
						       const ShadowMaskView& mask,
						       s16 src_x = 0, s16 src_y = 0) noexcept {
		if (!target.valid() || !mask.valid() || src_x < 0 || src_y < 0 ||
		    (src_x & 15) != 0 || target.width == 0u || target.height == 0u ||
		    (target.width & 15u) != 0u || target.plane_count != 6u ||
		    src_x + target.width > mask.width || src_y + target.height > mask.height) {
			return false;
		}
		const u16 words = u16(target.width / 16u);
		const u16 mask_words = u16(mask.stride() / 2u);
		const u32 source_offset = u32(src_y) * mask.stride() + u32(src_x & ~15) / 8u;
		if (words == 0u) return false;
		const u32 target_row_step = target.interleaved()
			? u32(target.row_bytes) * target.plane_count
			: target.row_bytes;
		graphics::BlitJob& job = plan.begin_blit_job(graphics::BlitJobKind::LogicBlit);
		job.source = graphics::BlitPtr {mask.bytes, s32(source_offset)};
		job.destination = graphics::BlitPtr {target.plane_address(5u)};
		job.words_per_row = words;
		job.height = target.height;
		job.source_words_per_row = mask_words;
		job.source_modulo_bytes = s16((s32(mask_words) - s32(words)) * 2);
		job.destination_modulo_bytes = graphics::mod16(
			s32(target_row_step) - s32(words) * 2);
		job.bitplane_count = 1u;
		job.source_shift = u8(src_x & 15);
		job.source_plane_stride_bytes = mask.stride();
		job.destination_plane_stride_bytes = target.plane_pointer_step();
		job.interleaved = false;
		job.minterm = 0x45u; // D = ~A | B: solo activa el plano 5 en la sombra.
		job.descending = false;
		return plan.commit_blit_job();
	}

	/// Variante CPU de `paint_ehb_halfbright`: OR de `~keep` en el plano 5.
	[[nodiscard]] static bool paint_cpu_ehb_halfbright(const graphics::BobTarget& target,
							  const ShadowMaskView& mask,
							  s16 src_x = 0, s16 src_y = 0) noexcept {
		if (!target.valid() || !mask.valid() || src_x < 0 || src_y < 0 ||
		    (target.width & 15u) != 0u || target.plane_count != 6u ||
		    src_x + target.width > mask.width || src_y + target.height > mask.height) {
			return false;
		}
		const u16 words = u16(target.width / 16u);
		const u16 shift = u16(src_x & 15);
		const u16 source_word_x = u16(src_x >> 4u);
		const u32 row_step = target.bitmap_row_bytes();
		const u8* source = mask.bytes.data();
		u8* plane = target.plane_address(5u).ptr();
		for (u16 y = 0u; y < target.height; ++y) {
			const u8* source_row = source + u32(src_y + y) * mask.stride();
			u8* destination = plane + u32(y) * row_step;
			for (u16 w = 0u; w < words; ++w) {
				const u32 at = u32(source_word_x + w) * 2u;
				const u16 first = eng::read_be16(source_row + at);
				const u16 next = (shift != 0u && at + 2u < mask.stride())
					? eng::read_be16(source_row + at + 2u) : 0u;
				const u16 keep = u16((first << shift) |
					(shift != 0u ? (next >> (16u - shift)) : 0u));
				const u32 dest_at = u32(w) * 2u;
				eng::write_be16(destination + dest_at,
					u16(eng::read_be16(destination + dest_at) | u16(~keep)));
			}
		}
		return true;
	}

	[[nodiscard]] static bool paint_cpu(const graphics::BobTarget& target,
					   const ShadowMaskView& mask,
					   s16 src_x = 0, s16 src_y = 0) noexcept {
		if (!target.valid() || !mask.valid() || src_x < 0 || src_y < 0 ||
		    (target.width & 15u) != 0u || src_x + target.width > mask.width ||
		    src_y + target.height > mask.height) return false;
		const u16 words = u16(target.width / 16u);
		const u16 shift = u16(src_x & 15);
		const u16 source_word_x = u16(src_x >> 4u);
		const u32 row_step = target.bitmap_row_bytes();
		const u8* source = mask.bytes.data();
		for (u16 p = 0u; p < target.plane_count; ++p) {
			u8* plane = target.plane_address(p).ptr();
			for (u16 y = 0u; y < target.height; ++y) {
				const u8* source_row = source + u32(src_y + y) * mask.stride();
				u8* destination = plane + u32(y) * row_step;
				for (u16 w = 0u; w < words; ++w) {
					const u32 at = u32(source_word_x + w) * 2u;
					const u16 first = eng::read_be16(source_row + at);
					const u16 next = (shift != 0u && at + 2u < mask.stride())
						? eng::read_be16(source_row + at + 2u) : 0u;
					const u16 keep = u16((first << shift) |
						(shift != 0u ? (next >> (16u - shift)) : 0u));
					const u32 dest_at = u32(w) * 2u;
					eng::write_be16(destination + dest_at,
						u16(eng::read_be16(destination + dest_at) & keep));
				}
			}
		}
		return true;
	}
};

} // namespace eng::map
