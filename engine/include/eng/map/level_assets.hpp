#pragma once

/// \file level_assets.hpp
/// **Manifiesto de bancos DMA externos** de un `eng::Level`: banco de tiles,
/// frames/máscaras de animación, arte de objetos y sombra. El bundle lleva la
/// geometría y los metadatos; este manifiesto liga los píxeles Chip que el
/// juego aporta una vez y que deben sobrevivir al nivel.
///
/// No posee memoria ni copia píxeles. Las vistas están etiquetadas por dominio
/// (`PatternTag`, `BobTag`, `MaskTag`) para que no se puedan intercambiar.

#include <eng/core/types/domains.hpp>
#include <eng/core/types/typed.hpp>

namespace eng::map {

/// Bancos externos de un nivel residente. Todos son opcionales salvo que el
/// contenido del bundle los exija (p. ej. `object_pair` para props/actores).
struct LevelAssets {
	ChipView<eng::PatternTag> tile_bank {};       ///< banco de tiles del campo.
	ChipView<eng::PatternTag> animation_sheet {}; ///< frames de animación de tiles.
	ChipView<eng::MaskTag> animation_masks {};    ///< máscaras 1bpp de animación.
	ChipView<eng::BobTag> object_sheet {};        ///< arte planar de objetos.
	ChipView<eng::MaskTag> object_masks {};       ///< máscara 1bpp de objetos.
	ChipView<eng::BobTag> object_pair {};         ///< hoja par interleaved de objetos.
	ChipView<eng::MaskTag> shadow {};             ///< máscara de sombra 1bpp.
	u8 object_planes = 0u;                        ///< planos del arte de objetos.

	[[nodiscard]] constexpr bool has_object_pair() const noexcept {
		return !object_pair.empty() && object_planes != 0u;
	}
	/// `true` si hay sheet planar y mascara separada.
	[[nodiscard]] constexpr bool has_object_sheet() const noexcept {
		return !object_sheet.empty() && !object_masks.empty() && object_planes != 0u;
	}
};

} // namespace eng::map
