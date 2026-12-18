#pragma once

/// \file bitmap_view.hpp
/// **Zona rectangular de memoria gráfica** (no propietaria): planos + geometría + layout, con la
/// **memoria etiquetada** (tag de dominio + **banco** Chip/Fast). Es la abstracción común de todo lo
/// que representa un **área gráfica**: sprites de hardware, BOBs, zonas del framebuffer, viewports.
///
/// El **dueño** es un `gfx::Bitmap` (o un `Block<Tag, Bank>`); esta vista es la que **viaja** por las
/// APIs (como un `Span`, pero de zona gráfica). El **banco en el tipo** (`MemView<Tag, Bank>`) hace
/// que un área Chip **no** se pueda usar donde se exige Fast y al revés — y elegir el camino (Blitter
/// DMA vs C2P por CPU) según los tags. Ver `docs/engine/architecture/BLITTER_INTENT_QUEUE.md` §7.
///
/// Sustituye al `BobTarget` (`u8*` suelto): misma geometría (base/row_bytes/planos/layout) pero con
/// la **procedencia en el tipo**, sin `u8*`.

#include <eng/core/math/arith.hpp>
#include <eng/core/types/memory_kind.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/graphics/plane_layout.hpp>
#include <eng/graphics/target_bounds.hpp>

namespace eng::graphics {

/// Límites de transferencias bitmap con el Blitter OCS/ECS. Referencia: AHRM, capítulo 6,
/// descripción de BLTSIZE (anchura 1..64 words, altura 1..1024 filas), y seis BPLxPT lores.
inline constexpr eng::u16 kBlitterMaxWordsPerRow = 64u;
inline constexpr eng::u16 kBlitterMaxRows = 1024u;
inline constexpr eng::u8 kBlitterMaxPlanes = 6u;
inline constexpr eng::u8 kBlitterCookieCutPlanes = 5u;
inline constexpr eng::u8 kPixelsPerByte = 8u;
inline constexpr eng::u8 kBytesPerBlitterWord = sizeof(eng::u16);
inline constexpr eng::u8 kPixelsPerBlitterWord = kBytesPerBlitterWord * kPixelsPerByte;

/// Vista de una zona rectangular. `Bank = Chip` por defecto (el caso DMA: `BPLxPT`/Blitter/Copper).
/// \tparam Tag etiqueta de tipo que identifica el recurso o destino
template <class Tag, eng::MemoryKind Bank = eng::MemoryKind::Chip>
struct BitmapView {
	eng::MemView<Tag, Bank> planes {}; ///< memoria de la zona (tag + banco) + tamaño en bytes
	eng::u16 width = 0;                ///< ancho en píxeles
	eng::u16 height = 0;               ///< alto en píxeles
	eng::u16 row_bytes = 0;            ///< bytes por fila de UN plano (0 = width/8)
	eng::u8 plane_count = 0;           ///< profundidad (1..6)
	PlaneLayout layout = PlaneLayout::Interleaved;
	/// Paso explícito entre planos en bytes (0 = derivarlo de `layout`/`row_bytes`/`height`). Sirve
	/// a geometrías no estándar (p. ej. dual playfield de un bitmap: planos de PF1 intercalados con
	/// PF2 cada `2 × row_bytes`, que la fórmula `row × height` no produce).
	eng::u32 plane_step = 0;

	/// ¿Zona con memoria y geometría? (`planes` no vacío y ancho/alto/planos no nulos.)
	[[nodiscard]] constexpr bool valid() const noexcept {
		return !planes.empty() && width != 0u && height != 0u && plane_count != 0u;
	}
	/// Palabras por fila (`BLTSIZE` bajo): `row_bytes / 2`.
	[[nodiscard]] constexpr eng::u16 words_per_row() const noexcept {
		return static_cast<eng::u16>(row_bytes / kBytesPerBlitterWord);
	}
	/// Bytes por fila del bitmap **completo**: `row_bytes × planos` si interleaved, `row_bytes` si
	/// separado.
	[[nodiscard]] constexpr eng::u32 bitmap_row_bytes() const noexcept {
		return layout == PlaneLayout::Interleaved
			       ? static_cast<eng::u32>(row_bytes) * plane_count
			       : row_bytes;
	}
	/// **Paso entre punteros de plano** (`BPLxPT`): `row_bytes` si interleaved (los planos van
	/// palabra a palabra por línea) o `row_bytes × height` si separados (plano contiguo).
	[[nodiscard]] constexpr eng::u32 plane_pointer_step() const noexcept {
		return plane_step != 0u
			       ? plane_step
			       : (interleaved() ? row_bytes
						: static_cast<eng::u32>(row_bytes) * height);
	}
	/// ¿Planos interleaved (fila a fila) o contiguos (plano a plano)?
	[[nodiscard]] constexpr bool interleaved() const noexcept {
		return layout == PlaneLayout::Interleaved;
	}
	/// **Base del plano 0 (fila 0) mutable**: es el **destino** natural de un Blit. Sale del
	/// `Address<Bank>` (`ptr()`), el escape explícito de la frontera. Es un `const`-method como un
	/// puntero-miembro: la vista no cambia, el almacén sí puede escribirse.
	[[nodiscard]] constexpr eng::u8* data() const noexcept { return planes.address(0).ptr(); }
	/// Base **constante** (el caso origen: fuente de un Blit/Copper).
	[[nodiscard]] constexpr const eng::u8* cdata() const noexcept { return planes.data(); }
	/// Dirección tipada por el banco del plano `p` (`off` en bytes extra): para `BPLxPT`.
	[[nodiscard]] constexpr eng::Address<Bank> plane_address(eng::u8 p, eng::s32 off = 0) const noexcept {
		return planes.address(static_cast<eng::s32>(plane_pointer_step()) * p + off);
	}
	/// Nº de bytes que ocupa la zona (para validar la reserva). Sin `__mulsi3`: dos
	/// `mulu.w` (16×16) con `mulu32x16`, porque esto puede ejecutarse por BOB/frame.
	[[nodiscard]] constexpr eng::u32 byte_count() const noexcept {
		return eng::math::mulu32x16(eng::math::mulu16(row_bytes, height), plane_count);
	}
	/// **Bytes que la geometría usa de verdad**: cubre todas las direcciones que pueden
	/// tocar los blits de BOB (incluido un `plane_step` explícito, p. ej. los planos de un
	/// dual playfield). Es el límite contra el que se valida la reserva (`planes.size()`):
	/// dibujar fuera de él escribiría en el buffer contiguo.
	[[nodiscard]] constexpr eng::u32 storage_bytes_used() const noexcept {
		if (row_bytes == 0u || height == 0u || plane_count == 0u) {
			return 0u;
		}
		if (plane_step == 0u) {
			return byte_count(); // interleaved y planar estándar usan la misma cuenta
		}
		const eng::u32 row_bytes_total = eng::math::mulu16(row_bytes, height);
		return eng::math::mulu32x16(plane_pointer_step(), static_cast<eng::u16>(plane_count - 1u)) +
		       row_bytes_total;
	}
	/// **Límites de memoria** (base Chip + bytes usados) para que el `FramePlan` valide los
	/// blits contra la reserva. Inactivo si la geometría no está completa.
	[[nodiscard]] constexpr TargetBounds bound() const noexcept
		requires (Bank == eng::MemoryKind::Chip) {
		if (row_bytes == 0u || plane_count == 0u || height == 0u) {
			return {};
		}
		return TargetBounds {planes.address(0), storage_bytes_used()};
	}
};

/// Zona DMA (Chip): la que puede ver el Blitter/Copper (`BPLxPT`).
/// \tparam Tag etiqueta de tipo que identifica el recurso o destino
template <class Tag>
using ChipBitmapView = BitmapView<Tag, eng::MemoryKind::Chip>;

/// Decode una vista de bytes **certificada en Chip** como bitmap planar con geometría.
/// Es la decodificación de frontera para assets crudos cargados por `AssetRuntime` o
/// `load_file<PlaneTag>`: valida ancho múltiplo de 16, planos 1..6 y que la reserva
/// cubra `row_bytes * height * planes`; no copia ni posee memoria.
/// \tparam Tag dominio de la vista de bytes (normalmente `eng::PlaneTag`).
/// \param bytes bytes de la hoja en Chip (procedencia certificada por el tipo).
/// \param width ancho en píxeles (múltiplo de 16).
/// \param height alto en píxeles.
/// \param planes profundidad en planos (1..6).
/// \param layout layout interleaved o planar de los planos.
/// \return vista de bitmap o vista vacía/inválida si la geometría o el tamaño no cuadran.
template <class Tag>
[[nodiscard]] constexpr ChipBitmapView<Tag> planar_bitmap_view(
	ChipView<Tag> bytes, eng::u16 width, eng::u16 height, eng::u8 planes,
	PlaneLayout layout = PlaneLayout::Interleaved) noexcept {
	ChipBitmapView<Tag> out {};
	if (width == 0u || height == 0u || planes == 0u || planes > kBlitterMaxPlanes ||
	    (width & 15u) != 0u) {
		return out;
	}
	const eng::u16 row_bytes = width >> 3u;
	const eng::u32 need = eng::math::mulu16(row_bytes, height) * planes;
	if (bytes.size() < need) return out;
	out.planes = bytes.subview(0u, need);
	out.width = width;
	out.height = height;
	out.row_bytes = row_bytes;
	out.plane_count = planes;
	out.layout = layout;
	return out;
}
/// Zona de trabajo en Fast (p. ej. chunky antes de un C2P). No DMA.
/// \tparam Tag etiqueta de tipo que identifica el recurso o destino
template <class Tag>
using FastBitmapView = BitmapView<Tag, eng::MemoryKind::Fast>;
/// Zona en Slow RAM (Agnus no la ve: **no** es DMA-visible, como Fast). Se declara por completitud
/// del medio; su uso normal es trabajo de CPU con el banco explícito en el tipo.
/// \tparam Tag etiqueta de tipo que identifica el recurso o destino
template <class Tag>
using SlowBitmapView = BitmapView<Tag, eng::MemoryKind::Slow>;

} // namespace eng::graphics
