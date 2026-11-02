#pragma once

/// \file sprite_cursor.hpp
/// **Cursor hardware manual y reutilizable** (`eng::ui::SpriteCursor`): une un
/// bitmap DAT/DATB de 16 px (o varios tiles de 16 px) al `SpriteManager` de una
/// escena. No posee memoria: el llamador entrega el bloque **Chip** reservado por
/// la escena y las words mutables del mismo bloque; `bind()` solo guarda vistas.
///
/// El cursor es independiente del mapa, del juego y del mini-SO. La posición se
/// fija explícitamente con `set_position`/`move_by`; `commit()` publica la
/// configuración en el `SpriteManager` y debe llamarse después de moverlo.
/// `MiniOsCursor` es la variante que consume eventos del mini-SO; esta clase es
/// la pieza manual de bajo nivel.
///
/// **Canal:** por defecto 6. En una escena con `DDFSTRT=$30` (el fetch extra del
/// scroll horizontal) el canal 7 queda deshabilitado por hardware (AHRM 3.ª,
/// “Horizontal Scrolling”, p. 82: *this will disable sprite 7*). En un juego sin
/// ese fetch el llamador puede elegir 7; si convive con el OS, recordar que
/// Intuition usa el sprite 0 para su puntero. El canal es un argumento explícito
/// de `bind()` para que la política no quede escondida en la demo.
///
/// **Formato:** `CursorBitmap::dat` es la palabra DAT y `datb` la DATB de cada
/// línea (AHRM cap. 4, “Sprite Data”); están intercaladas por línea en el bloque
/// del `SpriteManager`. `height` puede ser menor que 16 para iconos pequeños.

#include <eng/core/types/typed.hpp>
#include <eng/graphics/sprite_manager.hpp>

namespace eng::ui {

/// **Bitmap de un cursor**: cuerpo (DAT) y contorno/segundo color (DATB).
/// Las dos vistas son de solo lectura y viven en ROM/rodata del llamador; el
/// cursor copia sus words al bloque Chip mutable al hacer `set_bitmap()`.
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

/// Cursor manual asociado a un `SpriteManager`.
///
/// Uso típico:
/// ```cpp
/// eng::ui::SpriteCursor cursor;
/// if (!cursor.bind(scene.sprites(), scene.sprite_data_view(),
///                  scene.sprites().sprite_words())) return;
/// cursor.set_bitmap(eng::ui::cursor_shapes::kArrow);
/// cursor.set_position(160, 128);
/// cursor.commit();
/// ```
/// `bind` no reserva memoria y no toca el hardware. `set_bitmap` copia el arte
/// y hace commit; `set_position`/`move_by` solo actualizan el estado hasta el
/// siguiente `commit`, para que el llamador pueda agrupar cambios.
class SpriteCursor {
public:
	static constexpr eng::u8 kDefaultChannel = 6u;
	static constexpr eng::u16 kDefaultWidthWords = 1u;
	static constexpr eng::u8 kDefaultHeight = 16u;

	/// Liga el cursor al `SpriteManager` y al bloque DATA Chip de la escena.
	/// `data` y `words` deben apuntar al **mismo** bloque; el primero se usa como
	/// vista DMA y el segundo para escribir el bitmap. `channel` 0..7 es la
	/// política de hardware (ver la nota de cabecera sobre 7 y `DDFSTRT`).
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

	/// Copia `bitmap` al bloque DATA y publica inmediatamente la configuración.
	/// Falla sin tocar el `SpriteManager` si el bitmap o el bloque son pequeños.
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

	/// Oculta el canal (sin borrar el bitmap) o lo vuelve a publicar.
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
