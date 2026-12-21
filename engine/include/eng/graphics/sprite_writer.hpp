#pragma once

/// \file sprite_writer.hpp
/// Escritores tipados de arte para sprites hardware OCS: el llamador escribe filas o
/// pixeles y el engine empaqueta el layout correcto. `HwSpriteWriter<2>` escribe
/// DAT/DATB intercalados por fila (`VisualLayout::InterleavedDma`); `HwSpriteWriter<4>`
/// escribe 4 planos contiguos (`[plano*height + fila]`, `VisualLayout::PlanarContiguous`,
/// el que consume `cook_attached_pair`). `visual()` devuelve el `Visual` ya etiquetado:
/// no hay que recordar ni declarar el layout a mano.

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/raster_intent.hpp>

namespace eng::graphics {

template <u8 Planes>
class HwSpriteWriter;

template <>
class HwSpriteWriter<2u> {
public:
	static constexpr u8 kPlanes = 2u;

	constexpr HwSpriteWriter(eng::Span<u16> storage, u16 height) noexcept
	    : m_storage(storage), m_height(height) {}

	[[nodiscard]] constexpr bool valid() const noexcept {
		return m_height != 0u && m_height <= 128u &&
		       m_storage.size() >= static_cast<eng::usize>(m_height) * 2u;
	}

	constexpr void set_row(u16 y, u16 dat, u16 datb) noexcept {
		if (!valid() || y >= m_height) return;
		m_storage[y * 2u] = dat;
		m_storage[y * 2u + 1u] = datb;
	}

	constexpr void set_pixel(u16 x, u16 y, u8 color) noexcept {
		if (!valid() || x >= 16u || y >= m_height) return;
		const u16 bit = static_cast<u16>(0x8000u >> x);
		u16& dat = m_storage[y * 2u];
		u16& datb = m_storage[y * 2u + 1u];
		dat = static_cast<u16>((color & 1u) != 0u ? (dat | bit) : (dat & ~bit));
		datb = static_cast<u16>((color & 2u) != 0u ? (datb | bit) : (datb & ~bit));
	}

	[[nodiscard]] constexpr Visual visual() const noexcept {
		Visual v {};
		v.pixels = eng::Span<const u16> {m_storage.data(),
						 static_cast<eng::usize>(m_height) * 2u};
		v.w = 16u;
		v.h = m_height;
		v.bitplanes = 2u;
		v.layout = VisualLayout::InterleavedDma;
		return v;
	}

private:
	eng::Span<u16> m_storage {};
	u16 m_height = 0u;
};

template <>
class HwSpriteWriter<4u> {
public:
	static constexpr u8 kPlanes = 4u;

	constexpr HwSpriteWriter(eng::Span<u16> storage, u16 height) noexcept
	    : m_storage(storage), m_height(height) {}

	[[nodiscard]] constexpr bool valid() const noexcept {
		return m_height != 0u && m_height <= 128u &&
		       m_storage.size() >= static_cast<eng::usize>(m_height) * 4u;
	}

	constexpr void set_row(u16 y, u16 p0, u16 p1, u16 p2, u16 p3) noexcept {
		if (!valid() || y >= m_height) return;
		m_storage[y] = p0;
		m_storage[m_height + y] = p1;
		m_storage[static_cast<eng::usize>(m_height) * 2u + y] = p2;
		m_storage[static_cast<eng::usize>(m_height) * 3u + y] = p3;
	}

	constexpr void set_pixel(u16 x, u16 y, u8 color) noexcept {
		if (!valid() || x >= 16u || y >= m_height) return;
		const u16 bit = static_cast<u16>(0x8000u >> x);
		for (u8 pl = 0u; pl < 4u; ++pl) {
			u16& word = m_storage[static_cast<eng::usize>(pl) * m_height + y];
			word = static_cast<u16>((color & (1u << pl)) != 0u ? (word | bit)
									      : (word & ~bit));
		}
	}

	[[nodiscard]] constexpr Visual visual() const noexcept {
		Visual v {};
		v.pixels = eng::Span<const u16> {m_storage.data(),
						 static_cast<eng::usize>(m_height) * 4u};
		v.w = 16u;
		v.h = m_height;
		v.bitplanes = 4u;
		v.layout = VisualLayout::PlanarContiguous;
		return v;
	}

private:
	eng::Span<u16> m_storage {};
	u16 m_height = 0u;
};

} // namespace eng::graphics
