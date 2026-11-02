#pragma once

#include <eng/core/types/typed.hpp>
#include <eng/graphics/sprite_manager.hpp>

namespace eng::ui {

struct CursorBitmap {
	eng::Span<const eng::u16> dat {};
	eng::Span<const eng::u16> datb {};
	eng::u8 height = 0u;
	eng::u8 width_words = 1u;
	eng::u8 reserved = 0u;

	[[nodiscard]] constexpr bool valid() const noexcept {
		const eng::usize words = static_cast<eng::usize>(height) * width_words;
		return height != 0u && height <= 128u && width_words >= 1u && width_words <= 2u &&
		       dat.size() >= words && datb.size() >= words;
	}
};

class SpriteCursor {
public:
	static constexpr eng::u8 kDefaultChannel = 6u;
	static constexpr eng::u16 kDefaultWidthWords = 1u;
	static constexpr eng::u8 kDefaultHeight = 16u;

	[[nodiscard]] bool bind(eng::graphics::SpriteManager& sprites,
				eng::ChipView<eng::SpriteTag> data,
				eng::Words<eng::SpriteTag> words,
				eng::u8 channel = kDefaultChannel) noexcept {
		if (channel >= 8u || data.empty() || words.empty()) return false;
		m_sprites = sprites;
		m_data = data;
		m_words = words;
		m_channel = channel;
		return true;
	}

	[[nodiscard]] bool set_bitmap(const CursorBitmap& bitmap) noexcept {
		if (!bitmap.valid() || !m_sprites.valid()) return false;
		const eng::usize words = static_cast<eng::usize>(bitmap.height) * bitmap.width_words;
		const eng::usize bytes = words * 2u * sizeof(eng::u16);
		if (m_words.size() < words || m_data.size() < bytes) return false;
		for (eng::usize line = 0u; line < bitmap.height; ++line) {
			for (eng::usize w = 0u; w < bitmap.width_words; ++w) {
				m_words[line * bitmap.width_words * 2u + w] =
					bitmap.dat[line * bitmap.width_words + w];
				m_words[line * bitmap.width_words * 2u + bitmap.width_words + w] =
					bitmap.datb[line * bitmap.width_words + w];
			}
		}
		m_bitmap_width_words = bitmap.width_words;
		m_bitmap_height = bitmap.height;
		m_bitmap_bytes = static_cast<eng::u16>(bytes);
		return commit();
	}

	void set_visible(bool visible) noexcept {
		m_visible = visible;
		if (!m_sprites.valid()) return;
		if (!visible) {
			m_sprites->disable(m_channel);
		} else {
			(void)commit();
		}
	}

	[[nodiscard]] bool visible() const noexcept { return m_visible; }

	void set_position(eng::s16 x, eng::s16 y) noexcept {
		m_x = x;
		m_y = y;
	}

	void move_by(eng::s16 dx, eng::s16 dy) noexcept {
		m_x = static_cast<eng::s16>(m_x + dx);
		m_y = static_cast<eng::s16>(m_y + dy);
	}

	[[nodiscard]] eng::s16 x() const noexcept { return m_x; }
	[[nodiscard]] eng::s16 y() const noexcept { return m_y; }
	[[nodiscard]] eng::u8 channel() const noexcept { return m_channel; }

	[[nodiscard]] bool commit() noexcept {
		if (!m_sprites.valid() || !m_visible || m_bitmap_bytes == 0u) return false;
		eng::graphics::SpriteConfig cfg {};
		cfg.enabled = true;
		cfg.data = m_data.subview(0u, m_bitmap_bytes);
		cfg.width_words = m_bitmap_width_words;
		cfg.height = m_bitmap_height;
		cfg.hpos = static_cast<eng::u16>(0x81 + m_x);
		cfg.vstart = static_cast<eng::u16>(0x2c + m_y);
		cfg.vstop = static_cast<eng::u16>(cfg.vstart + m_bitmap_height);
		m_sprites->set(m_channel, cfg);
		return true;
	}

private:
	eng::Ref<eng::graphics::SpriteManager> m_sprites {};
	eng::ChipView<eng::SpriteTag> m_data {};
	eng::Words<eng::SpriteTag> m_words {};
	eng::u8 m_channel = kDefaultChannel;
	eng::u8 m_bitmap_width_words = kDefaultWidthWords;
	eng::u8 m_bitmap_height = kDefaultHeight;
	eng::u16 m_bitmap_bytes = 0u;
	eng::s16 m_x = 0;
	eng::s16 m_y = 0;
	bool m_visible = true;
};

namespace cursor_shapes {

inline constexpr eng::u16 kArrowDat[] = {
	0x8000u, 0xc000u, 0xe000u, 0xf000u, 0xf800u, 0xfc00u, 0xfe00u, 0xff00u,
	0xff80u, 0xff00u, 0xf000u, 0xd800u, 0x8c00u, 0x0c00u, 0x0600u, 0x0000u,
};
inline constexpr eng::u16 kArrowDatB[] = {
	0x8000u, 0x4000u, 0x2000u, 0x1000u, 0x0800u, 0x0400u, 0x0200u, 0x0100u,
	0x0080u, 0x0100u, 0x1000u, 0x2400u, 0x4200u, 0x4200u, 0x0100u, 0x0000u,
};
inline constexpr eng::u16 kHandDat[] = {
	0x0000u, 0x0000u, 0x1c00u, 0x3e00u, 0x7f00u, 0x7f00u, 0x7f00u, 0x7f00u,
	0x7f00u, 0x3e00u, 0x3e00u, 0x1c00u, 0x0800u, 0x0800u, 0x0000u, 0x0000u,
};
inline constexpr eng::u16 kHandDatB[] = {
	0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
	0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
};

inline constexpr CursorBitmap kArrow {kArrowDat, kArrowDatB, 16u, 1u, 0u};
inline constexpr CursorBitmap kHand {kHandDat, kHandDatB, 16u, 1u, 0u};

} // namespace cursor_shapes

} // namespace eng::ui
