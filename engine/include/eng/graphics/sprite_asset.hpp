#pragma once

/// \file sprite_asset.hpp
/// **Sprite de juego**: un BOB con nombre de dominio. Reúne en un solo valor la geometría
/// (ancho/alto/planos/frames), la hoja de frames (y su máscara opcional) y la política de
/// dibujo/borrado, de modo que el juego llama `sprite.draw(plan, target, frame, x, y)` sin
/// conocer módulos, minterns ni strides.
///
/// Es la capa de juego sobre `graphics::bob`: el contrato de la hoja, el cookie-cut y el
/// desplazamiento fino siguen viviendo en `bob.hpp` (una sola verdad); este tipo solo los
/// expone con un vocabulario de objeto. Como la geometría viaja **con** el asset, no se
/// puede dibujar con un número de planos o un layout que no le correspondan.
///
/// No confundir con `graphics/sprite.hpp`, que describe **sprites hardware**
/// (`HwSpriteTemplate`/`HwSpritePlacement`); éste es el objeto de bitmap (BOB) que dibuja el
/// Blitter. Ver `docs/engine/architecture/PUBLIC_GAME_API.md` §2.1.1.
///
/// ```cpp
/// eng::graphics::Bob b {};
/// b.sheet = sheet; b.width = 32; b.height = 32; b.planes = 3; b.draw = BobDraw::Or;
/// const eng::graphics::Sprite nave {b};   // o el `Bob` ya cocinado del asset
/// // por frame:
/// nave.draw(plan, target, frame, x, y);   // añade el/los BlitJob(s)
/// ```
///
/// El `BobTarget` (destino) lo prepara el **contexto de dispositivo** (p. ej.
/// `Scene::bob_target()`), no el juego. Ver
/// `docs/reference/amiga/techniques/interleaved-bob-single-blit.md`.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/bob.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/raster_intent.hpp>

namespace eng::graphics {

/// Asset de sprite de juego (BOB): geometría + hoja + máscara + política, sin poseer memoria.
class Sprite {
public:
	constexpr Sprite() = default;
	/// Envuelve un `Bob` ya descrito. `sheet_bytes`/`mask_bytes` son el tamaño de la hoja y la
	/// máscara (0 = desconocido); se necesitan para exponer la **vista de dominio** `visual()`.
	explicit constexpr Sprite(const Bob& b, u32 sheet_bytes = 0u, u32 mask_bytes = 0u) noexcept
		: m_bob(b), m_sheet_bytes(sheet_bytes), m_mask_bytes(mask_bytes) {}

	[[nodiscard]] constexpr u16 width() const noexcept { return m_bob.width; }
	[[nodiscard]] constexpr u16 height() const noexcept { return m_bob.height; }
	[[nodiscard]] constexpr u8 planes() const noexcept { return m_bob.planes; }
	[[nodiscard]] constexpr u8 frames() const noexcept { return m_bob.frame_count; }
	[[nodiscard]] constexpr BobLayout layout() const noexcept { return m_bob.layout; }
	[[nodiscard]] constexpr BobDraw draw_mode() const noexcept { return m_bob.draw; }
	[[nodiscard]] constexpr u32 sheet_bytes() const noexcept { return m_sheet_bytes; }
	[[nodiscard]] constexpr u32 mask_bytes() const noexcept { return m_mask_bytes; }
	/// `true` si tiene hoja y geometría mínima (ancho/alto/planos != 0).
	[[nodiscard]] constexpr bool valid() const noexcept {
		return !m_bob.sheet.empty() && m_bob.width != 0u && m_bob.height != 0u &&
		       m_bob.planes != 0u;
	}

	/// El `Bob` subyacente (para APIs que aún piden el tipo de bajo nivel).
	[[nodiscard]] constexpr const Bob& bob() const noexcept { return m_bob; }
	[[nodiscard]] constexpr Bob& bob() noexcept { return m_bob; }

	/// **Vista de dominio** (`Visual`) equivalente, para el camino de actores/planner (un único
	/// descriptor de objeto). El campo `pixels` queda vacío si no se declaró `sheet_bytes`.
	[[nodiscard]] Visual visual() const noexcept {
		Visual v {};
		v.pixels = eng::Span<const u16> {reinterpret_cast<const u16*>(m_bob.sheet.data()),
						 m_sheet_bytes / 2u};
		v.mask = (!m_bob.mask.empty())
				 ? eng::Span<const u16> {reinterpret_cast<const u16*>(m_bob.mask.data()),
							 m_mask_bytes / 2u}
				 : eng::Span<const u16> {};
		v.w = m_bob.width;
		v.h = m_bob.height;
		v.bitplanes = m_bob.planes;
		v.frame_count = m_bob.frame_count;
		v.frame_stride = m_bob.frame_stride;
		return v;
	}

	/// Dibuja el frame `frame` en `(x, y)`. Añade el/los `BlitJob(s)` al plan.
	/// `false` si el sprite es inválido, el frame está fuera de rango, o el cookie-cut
	/// interleaved no lo cubre el ejecutor (ver `bob.hpp`).
	/// \param plan    plan del frame (recibe los blits).
	/// \param target  destino de BOBs (base, stride, planos, layout).
	/// \param frame   índice de frame (0 = primero).
	/// \param x,y     posición de pantalla del ancla.
	/// \return `false` si no se pudo encolar (ver arriba).
	[[nodiscard]] bool draw(FramePlan& plan, const BobTarget& target, u8 frame, s16 x,
				s16 y) const {
		return bob_draw(plan, m_bob, frame, x, y, target);
	}

	/// Borra la caja del sprite en `(x, y)` si su política es `BobErase::ClearRect`
	/// (con otro algoritmo no hace nada).
	/// \param plan    plan del frame (recibe el blit de borrado).
	/// \param target  destino de BOBs de la escena.
	/// \param x,y     posición de pantalla del ancla.
	/// \return `false` si no se pudo encolar.
	[[nodiscard]] bool erase(FramePlan& plan, const BobTarget& target, s16 x, s16 y) const {
		return bob_erase(plan, m_bob, x, y, target);
	}

private:
	Bob m_bob {};
	u32 m_sheet_bytes = 0u;
	u32 m_mask_bytes = 0u;
};

/// Decodifica una hoja de sprite **certificada en Chip** como `Sprite` de juego con
/// su geometría, validando que la reserva cubra todos los frames. Es la frontera
/// tipada para sprites cargados por `AssetRuntime`/`load_file<BobTag>`.
/// \tparam Tag dominio de la vista de bytes (normalmente `eng::BobTag`).
/// \param sheet hoja planar/interleaved en Chip, sin ownership.
/// \param width ancho en píxeles; \param height alto en píxeles.
/// \param planes planos (1..6); \param frames número de frames (>=1).
/// \param frame_stride bytes entre frames (0 = derivar de la geometría).
/// \param layout layout de la hoja; \param draw minterm de dibujo.
/// \param mask_pack empaquetado de máscara (normalmente `None` si no hay máscara).
/// \return sprite listo para `draw` o sprite vacío si la geometría/tamaño no cuadran.
[[nodiscard]] constexpr Sprite decode_sprite_view(
	ChipView<BobTag> sheet, u16 width, u16 height, u8 planes, u8 frames = 1u,
	u32 frame_stride = 0u, BobLayout layout = BobLayout::Interleaved,
	BobDraw draw = BobDraw::CookieCut, BobMaskPack mask_pack = BobMaskPack::SeparatePlane) noexcept {
	if (sheet.empty() || width == 0u || (width & 7u) != 0u || height == 0u || planes == 0u || planes > 6u || frames == 0u) {
		return {};
	}
	const u32 frame_bytes = (width >> 3u) * height * planes;
	if (frame_bytes == 0u) return {};
	const u32 step = frame_stride != 0u ? frame_stride : frame_bytes;
	if (step == 0u || sheet.size() < step * frames) return {};
	Bob bob {};
	bob.sheet = sheet;
	bob.width = width;
	bob.height = height;
	bob.planes = planes;
	bob.frame_count = frames;
	bob.frame_stride = step;
	bob.layout = layout;
	bob.draw = draw;
	bob.mask_pack = mask_pack;
	return Sprite {bob, step * frames, 0u};
}

} // namespace eng::graphics
