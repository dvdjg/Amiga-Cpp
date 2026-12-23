#pragma once

/// \file scroll_stage.hpp
/// **Escenario de scroll flat con HUD y sprites HW** (`eng::playfield::ScrollStage`):
/// envuelve `FlatScrollPlayfield` (mundo bitmap interleaved con cámara) +
/// `XlimitedDisplayComposer` (copperlist de doble buffer, scroll por punteros y
/// placements de sprite) + una franja opcional `HudStrip` como `OverlayZone`.
///
/// El juego solo declara mundo/ventana/paleta, mueve la cámara, publica placements
/// ordenados y aplica operaciones HUD; no construye Copper ni toca el compositor.
/// El backend debe ofrecer `memory_manager()` y `install`/`takeover` vía el compositor.

#include <eng/core/types/types.hpp>
#include <eng/field/flat_playfield.hpp>
#include <eng/field/xlimited.hpp>
#include <eng/hud/strip.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {

struct ScrollStageConfig {
	u16 world_w = 0;
	u16 world_h = 0;
	u16 view_w = 320;
	u16 view_h = 208;
	u8 planes = 2;
	u16 fetch_bytes = 42;
};

class ScrollStage {
public:
	/// **Arranca el campo bitmap con cámara** (`FlatScrollPlayfield`) en el `MemoryManager`
	/// dado. Reserva el mundo en Chip y fija límites de cámara; llamar antes que
	/// `init_composer`/`bind_hud`.
	/// \param memory  gestor de memoria (bloques Chip tipados).
	/// \param cfg     tamaño del mundo/ventana, planos y fetch del DDF.
	/// \return `false` si la configuración es inválida o no cabe el bitmap.
	[[nodiscard]] bool begin(MemoryManager& memory, const ScrollStageConfig& cfg) noexcept {
		if (!m_field.begin(memory, {.world_w = cfg.world_w, .world_h = cfg.world_h,
					     .view_w = cfg.view_w, .view_h = cfg.view_h,
					     .planes = cfg.planes, .fetch_bytes = cfg.fetch_bytes})) {
			return false;
		}
		m_view_w = cfg.view_w;
		m_view_h = cfg.view_h;
		m_planes = cfg.planes;
		return true;
	}

	/// **Inicializa el compositor de display** (`XlimitedDisplayComposer`) con la paleta y el
	/// presupuesto de copperlist indicados, usando los planos de `begin`.
	/// \param memory        gestor de memoria (doble buffer de Copper en Chip).
	/// \param palette       paleta del campo (mundo + sprites COLOR16-31).
	/// \param copper_bytes  bytes de cada bloque de copperlist (doble buffer).
	/// \return `false` si la paleta está vacía o no cabe el buffer de Copper.
	[[nodiscard]] bool init_composer(MemoryManager& memory, PaletteWords palette,
					 u16 copper_bytes = 4096u) noexcept {
		XlimitedDisplayComposer::Config cfg {};
		cfg.palette = palette;
		cfg.copper_bytes = copper_bytes;
		cfg.planes = m_planes;
		cfg.ddfstrt = 0x0030u;
		cfg.ddfstop = 0x00d0u;
		return m_comp.init(memory, cfg);
	}

	/// Liga una franja HUD (`HudStrip`) que se mostrará en la zona inferior.
	[[nodiscard]] bool bind_hud(eng::Block<eng::PlaneTag>& planes_block,
				    const eng::hud::HudStripConfig& cfg,
				    PaletteWords palette) noexcept {
		if (!m_strip.bind(planes_block, cfg)) return false;
		m_hud_palette = palette;
		m_has_hud = true;
		return true;
	}

	[[nodiscard]] FlatScrollPlayfield& field() noexcept { return m_field; }
	[[nodiscard]] const FlatScrollPlayfield& field() const noexcept { return m_field; }
	[[nodiscard]] eng::hud::HudStrip& hud() noexcept { return m_strip; }
	[[nodiscard]] bool hud_bound() const noexcept { return m_has_hud; }
	[[nodiscard]] eng::u32 debug_patch_hits() const noexcept { return m_comp.debug_patch_hits(); }
	[[nodiscard]] eng::u32 debug_full_emits() const noexcept { return m_comp.debug_full_emits(); }

	/// Fija la cámara (px de mundo) en el campo; se aplica en el siguiente `compose(`.
	/// \param x  posición horizontal de la cámara (px de mundo).
	/// \param y  posición vertical de la cámara (px de mundo; 0 por defecto).
	void set_camera(eng::s32 x, eng::s32 y = 0) noexcept {
		m_field.cam_x().position = x;
		m_field.cam_y().position = y;
	}

	/// Publica los placements HW del frame en el compositor (lista ordenada por `vstart` no
	/// decreciente; el `Span` es no propietario y debe sobrevivir al siguiente `compose`).
	/// \param placements  placements de sprite hardware del frame.
	void set_sprite_placements(eng::Span<const eng::graphics::HwSpritePlacement> placements) noexcept {
		m_comp.set_sprite_placements(placements);
	}

	/// Compone e instala la copperlist del frame (con overlay HUD si está ligado).
	/// \tparam Backend backend del `App` (solo necesita `install`-able por `m_comp`).
	/// \param backend backend sobre el que se publica la lista.
	/// \return `false` si no hay vista válida o la emisión falla.
	template <typename Backend>
	[[nodiscard]] bool compose(Backend& backend) noexcept {
		bool ok = false;
		if (m_has_hud) {
			XlimitedDisplayComposer::OverlayZone hud {};
			hud.view = m_strip.canvas().hardware_view();
			hud.palette = m_hud_palette;
			hud.palette_colors = 4u;
			ok = m_comp.compose(m_field.hardware_view(), &hud);
		} else {
			ok = m_comp.compose(m_field.hardware_view());
		}
		if (ok) m_comp.install(backend);
		return ok;
	}

	/// **Toma el control del display** con la primera copperlist compuesta.
	/// \tparam Backend backend del `App` (delega en `m_comp.takeover`).
	/// \param backend backend que recibe el takeover.
	template <typename Backend>
	void takeover(Backend& backend) noexcept {
		m_comp.takeover(backend);
	}

private:
	FlatScrollPlayfield m_field {};
	XlimitedDisplayComposer m_comp {};
	eng::hud::HudStrip m_strip {};
	PaletteWords m_hud_palette {};
	u16 m_view_w = 0;
	u16 m_view_h = 0;
	u8 m_planes = 2;
	bool m_has_hud = false;
};

} // namespace eng::playfield
