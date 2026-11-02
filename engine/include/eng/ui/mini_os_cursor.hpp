#pragma once

#include <eng/os/message.hpp>
#include <eng/ui/sprite_cursor.hpp>

namespace eng::ui {

class MiniOsCursor {
public:
	enum class Mode : eng::u8 { Manual = 0u, MiniOs = 1u };

	static constexpr eng::u16 kDataBytes =
		static_cast<eng::u16>(SpriteCursor::kDefaultHeight * SpriteCursor::kDefaultWidthWords * 4u);

	[[nodiscard]] bool bind(eng::graphics::SpriteManager& sprites,
				eng::ChipView<eng::SpriteTag> data,
				eng::Words<eng::SpriteTag> words,
				eng::u8 channel = SpriteCursor::kDefaultChannel) noexcept {
		if (!m_cursor.bind(sprites, data, words, channel)) return false;
		m_idle = cursor_shapes::kArrow;
		m_pressed = cursor_shapes::kHand;
		m_has_pressed = true;
		return m_cursor.set_bitmap(m_idle);
	}

	void set_mode(Mode mode) noexcept { m_mode = mode; }
	[[nodiscard]] Mode mode() const noexcept { return m_mode; }

	void set_bounds(eng::s16 max_x, eng::s16 max_y) noexcept {
		m_max_x = max_x;
		m_max_y = max_y;
		set_position(m_cursor.x(), m_cursor.y());
	}

	void set_idle_bitmap(const CursorBitmap& bitmap) noexcept {
		m_idle = bitmap;
		if (!m_left) (void)m_cursor.set_bitmap(m_idle);
	}

	void set_pressed_bitmap(const CursorBitmap& bitmap) noexcept {
		m_pressed = bitmap;
		m_has_pressed = bitmap.valid();
		if (m_left && m_has_pressed) (void)m_cursor.set_bitmap(m_pressed);
	}

	void set_position(eng::s16 x, eng::s16 y) noexcept {
		m_cursor.set_position(clamp_x(x), clamp_y(y));
	}

	[[nodiscard]] eng::s16 x() const noexcept { return m_cursor.x(); }
	[[nodiscard]] eng::s16 y() const noexcept { return m_cursor.y(); }
	[[nodiscard]] bool left() const noexcept { return m_left; }
	[[nodiscard]] eng::u8 buttons() const noexcept { return m_buttons; }

	void set_pressed(bool pressed) noexcept { update_buttons(pressed ? 1u : 0u); }

	[[nodiscard]] bool on_msg(const eng::os::Msg& msg) noexcept {
		switch (msg.type) {
		case eng::os::MsgType::MouseMove:
			update_buttons(msg.payload.mouse.buttons);
			if (m_mode == Mode::MiniOs) set_position(msg.payload.mouse.x, msg.payload.mouse.y);
			return true;
		case eng::os::MsgType::MouseButton:
			update_buttons(msg.payload.mouse.buttons);
			if (m_mode == Mode::MiniOs) set_position(msg.payload.mouse.x, msg.payload.mouse.y);
			return true;
		default:
			return false;
		}
	}

	[[nodiscard]] bool update() noexcept { return m_cursor.commit(); }

private:
	void update_buttons(eng::u8 next) noexcept {
		if (next == m_buttons) return;
		m_buttons = next;
		m_left = (next & 1u) != 0u;
		if (m_has_pressed) {
			(void)m_cursor.set_bitmap(m_left ? m_pressed : m_idle);
		}
	}

	[[nodiscard]] eng::s16 clamp_x(eng::s16 x) const noexcept {
		if (x < 0) return 0;
		return x > m_max_x ? m_max_x : x;
	}
	[[nodiscard]] eng::s16 clamp_y(eng::s16 y) const noexcept {
		if (y < 0) return 0;
		return y > m_max_y ? m_max_y : y;
	}

	SpriteCursor m_cursor {};
	CursorBitmap m_idle {};
	CursorBitmap m_pressed {};
	Mode m_mode = Mode::MiniOs;
	eng::s16 m_max_x = 319;
	eng::s16 m_max_y = 255;
	eng::u8 m_buttons = 0u;
	bool m_left = false;
	bool m_has_pressed = false;
};

} // namespace eng::ui
