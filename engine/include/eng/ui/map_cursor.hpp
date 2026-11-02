#pragma once

/// \file map_cursor.hpp
/// **Cursor manual del mapa** (`eng::ui::MapCursor`): envoltorio ligero sobre
/// el `SpriteManager` de una escena con flecha/mano de 16×16 y canal fijo 6.
/// Es la ruta validada de la demo 207; para nuevos juegos que necesiten elegir
/// canal o política usar `SpriteCursor`/`MiniOsCursor`.
///
/// **Por qué el canal 6:** el scroll horizontal de la 207 usa `DDFSTRT=$30`;
/// AHRM 3.ª, “Horizontal Scrolling”, p. 82 dice que ese fetch extra *disable
/// sprite 7*. No es un defecto: el 7 vuelve a estar disponible con `DDFSTRT=$38`.
/// Intuition reserva el sprite 0 para su puntero, no el 7.
///
/// La DATA debe ser un bloque Chip del tamaño de `kDataBytes`; esta clase no
/// posee memoria. `move()` publica inmediatamente el sprite.

#include <eng/core/types/typed.hpp>
#include <eng/graphics/sprite_manager.hpp>

namespace eng::ui {

/// Cursor manual de mapa, con formas de flecha y mano.
class MapCursor {
public:
	static constexpr eng::u16 kSize = 16u;
	static constexpr eng::u16 kChannel = 6u;
	// 32 words DAT/DATB + 2 words de fin de estructura (AHRM 4.ª,
	// "End-of-data Words"): el DMA lee ese par al alcanzar VSTOP y lo
	// interpreta como POS/CTL. Sin él lee memoria ajena y corrompe el display.
	static constexpr eng::u32 kDataWords = static_cast<eng::u32>(kSize) * 2u + 2u;
	static constexpr eng::u32 kDataBytes = kDataWords * 2u;

	enum class Shape : eng::u8 { Arrow = 0u, Hand = 1u };

	[[nodiscard]] bool bind(eng::graphics::SpriteManager& sprites,
				eng::ChipView<eng::SpriteTag> data,
				eng::Words<eng::SpriteTag> words) noexcept {
		if (data.size() < kDataBytes || words.size() < kDataWords) return false;
		m_sprites = sprites;
		m_data = data.subview(0u, kDataBytes);
		m_words = words;
		set_shape(Shape::Arrow);
		return true;
	}

	void set_shape(Shape shape) noexcept {
		if (!m_sprites.valid()) return;
		m_shape = shape;
		write_bitmap(shape);
		m_sprites->set(kChannel, config());
	}

	void move(eng::s16 x, eng::s16 y) noexcept {
		m_x = x;
		m_y = y;
		if (!m_sprites.valid()) return;
		m_sprites->set(kChannel, config());
	}

	[[nodiscard]] constexpr eng::s16 x() const noexcept { return m_x; }
	[[nodiscard]] constexpr eng::s16 y() const noexcept { return m_y; }
	[[nodiscard]] constexpr Shape shape() const noexcept { return m_shape; }

private:
	[[nodiscard]] eng::graphics::SpriteConfig config() const noexcept {
		eng::graphics::SpriteConfig cfg {};
		cfg.enabled = true;
		cfg.data = m_data;
		cfg.width_words = 1u;
		cfg.height = kSize;
		cfg.hpos = static_cast<eng::u16>(0x81u + m_x);
		cfg.vstart = static_cast<eng::u16>(0x2cu + m_y);
		cfg.vstop = static_cast<eng::u16>(cfg.vstart + kSize);
		return cfg;
	}

	void write_bitmap(Shape shape) noexcept {
		const eng::u16* dat = shape == Shape::Hand ? kHandDat : kArrowDat;
		const eng::u16* datb = shape == Shape::Hand ? kHandDatB : kArrowDatB;
		for (eng::u16 i = 0u; i < kSize; ++i) {
			m_words[i * 2u + 0u] = dat[i];
			m_words[i * 2u + 1u] = datb[i];
		}
		m_words[kSize * 2u + 0u] = 0u;
		m_words[kSize * 2u + 1u] = 0u;
	}

	static constexpr eng::u16 kArrowDat[kSize] = {
		0x8000u, 0xc000u, 0xe000u, 0xf000u, 0xf800u, 0xfc00u, 0xfe00u, 0xff00u,
		0xff80u, 0xff00u, 0xf000u, 0xd800u, 0x8c00u, 0x0c00u, 0x0600u, 0x0000u,
	};
	static constexpr eng::u16 kArrowDatB[kSize] = {
		0x8000u, 0x4000u, 0x2000u, 0x1000u, 0x0800u, 0x0400u, 0x0200u, 0x0100u,
		0x0080u, 0x0100u, 0x1000u, 0x2400u, 0x4200u, 0x4200u, 0x0100u, 0x0000u,
	};
	static constexpr eng::u16 kHandDat[kSize] = {
		0x0000u, 0x0000u, 0x1c00u, 0x3e00u, 0x7f00u, 0x7f00u, 0x7f00u, 0x7f00u,
		0x7f00u, 0x3e00u, 0x3e00u, 0x1c00u, 0x0800u, 0x0800u, 0x0000u, 0x0000u,
	};
	static constexpr eng::u16 kHandDatB[kSize] = {
		0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
		0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u, 0x0000u,
	};

	eng::Ref<eng::graphics::SpriteManager> m_sprites {};
	eng::ChipView<eng::SpriteTag> m_data {};
	eng::Words<eng::SpriteTag> m_words {};
	Shape m_shape = Shape::Arrow;
	eng::s16 m_x = 160;
	eng::s16 m_y = 128;
};

} // namespace eng::ui
