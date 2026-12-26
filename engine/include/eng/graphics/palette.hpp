#pragma once

/// \file palette.hpp
/// **Paleta de juego**: valor de 32 colores RGB444 con las operaciones de *intención*
/// (`set`/`get`/`fill`/`fade`/`mix`) y una vía de publicación a un `FramePlan`.
///
/// Es la capa de ergonomía que faltaba sobre `Palette32` (almacenamiento) y
/// `eng::util` (aritmética de color): el juego escribe `pal.set(ColorIndex{1},
/// Color::rgb(15, 8, 0))` o `pal.fade(1, 2)` en vez de manipular a mano el array
/// `color[]` y llamar a `palette_scale`/`palette_lerp`. `Palette` **no** conoce
/// registros de hardware ni `color_register`: la materialización la decide el driver
/// (parche base del `FramePlan`, zona de Copper, doble buffer...).
///
/// ```text
///   Color (RGB444) · ColorIndex (0..31)     ← tipos de dominio
///   Palette (valor, 32 colores)             ← set/get/fill/fade/mix
///        │ words() / operator PaletteWords
///        ├─► Palette32 (almacenamiento)     ← base de escena EHB, fundido, ciclo
///        └─► FramePlan::add_base_palette_patch   (apply)
///
///   herramientas C++23: `constexpr` (fade/mix se evalúan en compilación) · tipos fuertes
/// ```

#include <eng/core/types/domains.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/color.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/palette32.hpp>

namespace eng {

/// Índice de un registro de color físico (0..31).
struct ColorIndex {
	u8 value = 0;
	[[nodiscard]] constexpr bool valid() const noexcept { return value < 32u; }
};

/// Construye un `ColorIndex` válido: recorta a `31` si `i` se sale (no hay índice inválido).
[[nodiscard]] constexpr ColorIndex color_index(u8 i) noexcept {
	return ColorIndex {static_cast<u8>(i < 32u ? i : 31u)};
}

/// Color RGB444 (`0x0RGB`) con constructores con nombre que validan el rango 0..15.
struct Color {
	u16 value = 0; ///< empaquetado `0x0RGB`

	/// Empaqueta tres componentes (0..15) en un color RGB444.
	[[nodiscard]] static constexpr Color rgb(u16 r, u16 g, u16 b) noexcept {
		return Color {eng::util::rgb444(r, g, b)};
	}
	/// Envuelve un `0x0RGB` ya empaquetado (se enmascara a 12 bits).
	[[nodiscard]] static constexpr Color from_raw(u16 rgb444) noexcept {
		return Color {static_cast<u16>(rgb444 & 0x0fffu)};
	}
	[[nodiscard]] constexpr u16 r() const noexcept { return eng::util::rgb444_r(value); }
	[[nodiscard]] constexpr u16 g() const noexcept { return eng::util::rgb444_g(value); }
	[[nodiscard]] constexpr u16 b() const noexcept { return eng::util::rgb444_b(value); }
	[[nodiscard]] constexpr bool operator==(Color o) const noexcept { return value == o.value; }
};

/// Paleta de 32 colores con operaciones de intención. Tipo de **valor**: se copia y se
/// pasa por referencia, no posee recursos ni apunta a hardware.
class Palette {
public:
	constexpr Palette() = default;
	/// Copia el contenido de una `Palette32` de escena (para tomar una instantánea).
	explicit constexpr Palette(const Palette32& src) noexcept : m_data(src) {}
	explicit constexpr Palette(PaletteWords src) noexcept { copy_from(src); }

	[[nodiscard]] static constexpr usize count() noexcept { return 32u; }
	[[nodiscard]] constexpr bool valid_index(ColorIndex i) const noexcept { return i.valid(); }

	/// Fija un color. El índice se recorta a 0..31 (no hay fallo que comprobar).
	/// \param i  índice de color (se recorta a 0..31).
	/// \param c  color RGB444.
	constexpr void set(ColorIndex i, Color c) noexcept {
		m_data.color[color_index(i.value).value] = static_cast<u16>(c.value & 0x0fffu);
	}
	/// \param i  índice de color (se recorta a 0..31).
	/// \return el color RGB444 de ese índice.
	[[nodiscard]] constexpr Color get(ColorIndex i) const noexcept {
		return Color {static_cast<u16>(m_data.color[color_index(i.value).value] & 0x0fffu)};
	}

	/// Pinta los 32 colores con `c`.
	/// \param c  color RGB444 para los 32 índices.
	constexpr void fill(Color c) noexcept {
		for (u8 i = 0; i < 32u; ++i) {
			m_data.color[i] = static_cast<u16>(c.value & 0x0fffu);
		}
	}
	constexpr void copy_from(const Palette32& src) noexcept { m_data = src; }
	/// Copia los colores de una vista (`PaletteWords`); rellena con negro si es más corta.
	constexpr void copy_from(PaletteWords src) noexcept {
		for (u8 i = 0; i < 32u; ++i) {
			m_data.color[i] = i < src.size() ? static_cast<u16>(src.data()[i] & 0x0fffu) : 0u;
		}
	}

	/// **Fundido *in place***: cada canal a `num/den` (`0` apaga la paleta, `num == den` la
	/// deja igual). Es `util::palette_scale` sobre los 32 colores.
	/// \param num,den  factor `num/den` (0 apaga; `num == den` deja igual).
	constexpr void fade(u16 num, u16 den) noexcept {
		(void)eng::util::palette_scale({m_data.color, 32u}, {m_data.color, 32u}, num, den);
	}
	/// Fundido desde `src` **sin** tocar `src` (`m_data[i] = scale(src[i], num, den)`).
	constexpr void fade_from(const Palette32& src, u16 num, u16 den) noexcept {
		(void)eng::util::palette_scale({m_data.color, 32u}, {src.color, 32u}, num, den);
	}
	/// **Interpola** `a`→`b` (`num == 0` deja `a`, `num == den` deja `b`) en el tramo
	/// `[first, first+count)`; el resto de colores queda igual a `a`. Es `util::palette_lerp`.
	/// \param a,b      paletas extremo (`num==0` → `a`, `num==den` → `b`).
	/// \param num,den  factor de mezcla.
	/// \param first    primer índice del tramo (def. 0).
	/// \param count    nº de colores (def. 32).
	constexpr void mix(const Palette32& a, const Palette32& b, u16 num, u16 den, u8 first = 0u,
			   u8 count = 32u) noexcept {
		m_data = a;
		usize n = 0u;
		if (first < 32u) {
			n = count;
			if (static_cast<usize>(first) + n > 32u) {
				n = 32u - first;
			}
		}
		(void)eng::util::palette_lerp({m_data.color + first, n}, {a.color + first, n},
					      {b.color + first, n}, num, den);
	}
	[[nodiscard]] constexpr const Palette32& storage() const noexcept { return m_data; }
	[[nodiscard]] constexpr Palette32& storage() noexcept { return m_data; }
	/// Vista de dominio para las APIs que piden `PaletteWords` (p. ej. `emit_palette`).
	[[nodiscard]] constexpr PaletteWords words() const noexcept { return m_data.words(); }
	constexpr operator PaletteWords() const noexcept { return m_data.words(); }

	/// Registra el parche base de paleta en el plan; el driver lo materializa. `false` si no
	/// cabe (límite de parches del plan).
	/// \param plan   plan del frame que recibe el parche.
	/// \param first  primer índice (def. 0).
	/// \param count  nº de colores (def. 32).
	/// \return `false` si no cabe (límite de parches).
	[[nodiscard]] bool apply(graphics::FramePlan& plan, u8 first = 0u, u8 count = 32u) const {
		return plan.add_base_palette_patch(words(), first, count);
	}

private:
	Palette32 m_data {};
};

/// **Efecto de fondo portable**: degradado vertical del color de fondo (índice de paleta 0).
/// El juego declara solo las paradas `colors` repartidas entre `top` (incluida) y `bottom`
/// (exclusiva, en líneas de pantalla; `0` = alto del display); el core decide cómo materializarlo
/// en cada máquina (cambios de paleta por raster/línea, bandas o CPU) sin que el juego conozca
/// registros ni técnica. Si `bottom < height`, se restaura el color base de `palette.color[0]` a
/// partir de `bottom`. Ver `GameDisplay::gradients` y `composition::add_background_gradients`.
struct BackgroundGradient {
	u16 top = 0u;             ///< Primera línea de pantalla del degradado (0..height-1).
	u16 bottom = 0u;          ///< Línea final exclusiva (0 = alto del display).
	PaletteWords colors {};   ///< Paradas RGB444 `0x0RGB` (>=1), repartidas en [top,bottom).
};

/// **Efectos portables por frame** que el juego pide al core sin conocer la técnica del
/// backend. `background_phase` desplaza las paradas de los `GameDisplay::gradients` (color
/// cycling por banda: 0 = estático, 1 = cada banda toma la parada siguiente, etc.). El core
/// lo aplica parcheando la lista ya materializada (Amiga: palabra de dato del MOVE de color en
/// VBlank) o recalculando paleta en cada frame en backends sin parcheo; si no puede, lo omite
/// sin error. Los campos nuevos (barras, tinte, scroll de banda) siguen el mismo contrato.
/// **Tinte de un rango de paleta** (flash/fade de un frame): `strength` 0..16 mezcla cada color
/// base del rango hacia `color` (RGB444). El core lo aplica con su mecanismo (Amiga: COLORxx).
struct PaletteTint {
	u8 first = 0u;      ///< Primer índice (0..31).
	u8 count = 0u;      ///< Nº de índices consecutivos (0 = sin tinte).
	u16 color = 0u;     ///< Color RGB444 de pico (`0x0RGB`).
	u8 strength = 0u;   ///< 0..16 (0 = color base, 16 = color de pico).
};

/// **Barra de paleta animada**: rota cíclicamente los colores base del rango `[first, first+count)`
/// en `phase` pasos. El core decide cómo (Amiga: escribe COLORxx en VBlank o parchea slots).
struct PaletteBar {
	u8 first = 0u;      ///< Primer índice (0..31).
	u8 count = 0u;      ///< Nº de índices (0..32-first; <2 = inactiva).
	u16 phase = 0u;     ///< Desplazamiento en pasos (módulo count).
};

/// **Efectos portables por frame** que el juego pide al core sin conocer la técnica del
/// backend. `background_phase` desplaza las paradas de los `GameDisplay::gradients` (color
/// cycling por banda); `bars` rota rangos de paleta; `tint` tiñe un rango. El core los aplica
/// parcheando la lista ya materializada (Amiga: MOVEs de color / COLORxx en VBlank) o
/// recalculando paleta en cada frame en backends sin parcheo; si no puede, lo omite sin error.
struct FrameEffects {
	static constexpr u8 kMaxBars = 2u;
	u16 background_phase = 0u; ///< Desplazamiento en paradas (unidades enteras) del degradado.
	PaletteBar bars[kMaxBars] {}; ///< Barras de paleta activas (las primeras `bar_count`).
	u8 bar_count = 0u;         ///< Nº de barras activas (0..kMaxBars).
	PaletteTint tint {};       ///< Tinte de un rango (count 0 = sin tinte).
};

/// **Capacidades de efectos del frontend** (portables, sin nombrar chipset): el core las usa
/// para resolver una intención como exacta, aproximada u omitida.
struct EffectCaps {
	bool palette_patch = false;    ///< Puede cambiar COLORxx por frame (registro/CRAM/CPU).
	bool palette_scanline = false; ///< Puede cambiar paleta por línea/banda (raster/CRAM).
	bool hardware_scroll = false;  ///< Tiene scroll de capa por hardware.
	bool framebuffer = false;      ///< Tiene framebuffer reescribible por CPU.
};

/// **Tipo de efecto** para consultar/resolver capacidades.
enum class EffectKind : u8 {
	PaletteEffect,    ///< Pulso/tinte/barra de paleta (un cambio por frame).
	PaletteScanline,  ///< Degradado/zonas de paleta por línea (BackgroundGradient).
	BackgroundScroll, ///< Scroll de una capa de fondo.
};

/// **Soporte de resolución** de un frontend para un tipo de efecto.
enum class EffectSupport : u8 { None = 0u, Approximate = 1u, Exact = 2u };

/// **Resuelve** el soporte de una intención según las capacidades del frontend:
/// - paleta por frame: exacta si `palette_patch`, aproximada si hay framebuffer, si no omitida;
/// - paleta por línea: exacta si `palette_scanline`, aproximada si `palette_patch` (bandas/CPU);
/// - scroll de fondo: exacto si `hardware_scroll`, aproximado si hay framebuffer (copia CPU).
[[nodiscard]] constexpr EffectSupport resolve_effect_support(EffectCaps caps,
							      EffectKind kind) noexcept {
	switch (kind) {
	case EffectKind::PaletteEffect:
		return caps.palette_patch ? EffectSupport::Exact
			: (caps.framebuffer ? EffectSupport::Approximate : EffectSupport::None);
	case EffectKind::PaletteScanline:
		return caps.palette_scanline ? EffectSupport::Exact
			: (caps.palette_patch ? EffectSupport::Approximate
			   : (caps.framebuffer ? EffectSupport::Approximate : EffectSupport::None));
	case EffectKind::BackgroundScroll:
		return caps.hardware_scroll ? EffectSupport::Exact
			: (caps.framebuffer ? EffectSupport::Approximate : EffectSupport::None);
	}
	return EffectSupport::None;
}

} // namespace eng
