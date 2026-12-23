#pragma once

/// \file flat_scroll_layer.hpp
/// **Capa de scroll plano** (`eng::playfield::FlatScrollLayer<Backend>`): envuelve un
/// `FlatScrollPlayfield` (mundo bitmap interleaved con cámara), su compositor de display
/// (`XlimitedDisplayComposer`, doble buffer de Copper) y una franja opcional `eng::hud::HudStrip`
/// compuesta como `OverlayZone`. Implementa `playfield::ScrollLayer<Backend>` para que el `App` la
/// arranque y la conduzca por frame (`App::add_scroll_layer`), de modo que el juego **no nombra**
/// memoria, compositor, Copper, `takeover` ni `install`.
///
/// ```cpp
/// playfield::FlatScrollLayer<eng::amiga::AmigaBackend> stage;
/// // init(App&):
/// stage.config() = { .world_w = 640, .world_h = 256, .view_w = 320, .view_h = 208,
///                    .planes = 2, .fetch_bytes = 42,
///                    .palette = PaletteWords {m_palette.color, 32u} };
/// stage.hud_config() = { .strip = {640, 48, 2, 0}, .palette = PaletteWords {m_hud_palette, 4u} };
/// stage.set_sprite_placements(m_dir.placements());   // antes del primer compose
/// app.add_scroll_layer(stage, scene::LayerRole::Background, {});  // begin + takeover
/// // el arte del mundo se pinta en stage.field().bitmap(); la cámara con stage.set_camera(x, y)
/// // update(): mover placements (span vivo) y actualizar HUD delta; el App llama a stage.frame()
/// ```
///
/// **Contrato**:
/// - `begin(memory, backend)` reserva el bitmap del mundo (y el lienzo HUD si está habilitado) en
///   Chip con los bloques tipados del `MemoryManager`, arranca el compositor y **toma el display**
///   con la primera copperlist. El contenido del mundo puede pintarse después (el `frame()`
///   siguiente parchea/presenta); si necesita **sprites en el primer frame**, llamar a
///   `set_sprite_placements` **antes** de registrar la capa (el número de placements forma parte
///   de la estructura de la copperlist; un cambio posterior reemite ambos bloques).
/// - `frame(backend)` (lo llama el `App` tras el `update` del juego) publica los placements
///   vigentes y compone/instala la copperlist (camino caliente: `patch()` de punteros + sprites).
/// - El juego conserva la propiedad de todo lo que pasa por `Span`: placements (del
///   `SpriteDirector`), paletas y el bloque HUD (lo posee la propia capa). La capa es
///   **no copiable** y su vida debe cubrir la del `App`.
/// - El HUD opcional se compone con la **misma geometría** que el campo (mismo `row_bytes` y
///   planos) para compartir `BPLMOD`; el compositor emite su split y su paleta al arrancar.

#include <eng/core/types/types.hpp>
#include <eng/field/flat_playfield.hpp>
#include <eng/field/scroll_layer.hpp>
#include <eng/field/xlimited.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/sprite_manager.hpp>
#include <eng/hud/strip.hpp>
#include <eng/memory/memory_manager.hpp>
#include <eng/scene/actor_types.hpp>

namespace eng::playfield {

/// Configuración de la capa plana (mundo, ventana, planos, paleta y presupuesto de Copper).
struct FlatScrollLayerConfig {
	u16 world_w = 0;       ///< ancho del mundo en píxeles (p. ej. 640)
	u16 world_h = 0;       ///< alto del mundo en píxeles (p. ej. 256)
	u16 view_w = 320;      ///< ancho de la ventana visible
	u16 view_h = 208;      ///< alto de la ventana visible (el resto hasta 256 puede ser HUD)
	u8 planes = 2;         ///< planos del playfield (1..6); el mismo que use el HUD
	u16 fetch_bytes = 42;  ///< fetch del DDF (42 con DDFSTRT=$30)
	PaletteWords palette {}; ///< paleta del campo (COLOR0..2^planes-1 + COLOR16-31 de sprites)
	u16 copper_bytes = 4096; ///< tamaño de cada bloque de copperlist (doble buffer)
};

/// Configuración del overlay HUD opcional (`HudStrip` en la franja inferior).
struct FlatScrollHudConfig {
	eng::hud::HudStripConfig strip {}; ///< geometría/planos/fondo del lienzo HUD
	PaletteWords palette {};           ///< paleta de la franja (COLOR0..2^planes-1 al split)
	bool enabled = false;              ///< true = componer la franja sobre el campo
};

/// Capa de scroll plano (ver cabecera del fichero). `Backend` es el backend concreto del `App`
/// (`begin`/`frame` reciben el tipo real, sin borrado).
template <class Backend>
class FlatScrollLayer final : public ScrollLayer<Backend> {
public:
	FlatScrollLayer() = default;
	FlatScrollLayer(const FlatScrollLayer&) = delete;
	FlatScrollLayer& operator=(const FlatScrollLayer&) = delete;

	/// Configuración del campo (rellenar antes de `App::add_scroll_layer`).
	[[nodiscard]] FlatScrollLayerConfig& config() noexcept { return m_cfg; }
	[[nodiscard]] const FlatScrollLayerConfig& config() const noexcept { return m_cfg; }
	/// Configuración del HUD opcional (rellenar antes de `App::add_scroll_layer`).
	[[nodiscard]] FlatScrollHudConfig& hud_config() noexcept { return m_hud_cfg; }
	[[nodiscard]] const FlatScrollHudConfig& hud_config() const noexcept { return m_hud_cfg; }

	/// Mundo bitmap con cámara (contenido y `hardware_view`); válido tras `begin`.
	[[nodiscard]] FlatScrollPlayfield& field() noexcept { return m_field; }
	[[nodiscard]] const FlatScrollPlayfield& field() const noexcept { return m_field; }
	/// Franja HUD ligada (válida si `hud_config().enabled`); el juego pinta su contenido y
	/// actualiza valores con `HudTextRow` (delta).
	[[nodiscard]] eng::hud::HudStrip& hud() noexcept { return m_hud; }
	[[nodiscard]] const eng::hud::HudStrip& hud() const noexcept { return m_hud; }
	/// ¿La franja HUD quedó ligada?
	[[nodiscard]] bool hud_bound() const noexcept { return m_hud_bound; }
	/// ¿El campo quedó arrancado?
	[[nodiscard]] bool ready() const noexcept { return m_ready; }

	/// Fija la cámara (px de mundo) saturada a los límites del mundo del campo (X `[1,
	/// world_w-view_w]`, Y `[0, world_h-view_h]`). El `App` llama a `frame()` después del
	/// `update`, así que el cambio entra en el mismo frame.
	/// \param x  posición horizontal de la cámara en píxeles de mundo.
	/// \param y  posición vertical de la cámara en píxeles de mundo (0 por defecto).
	void set_camera(eng::s32 x, eng::s32 y = 0) noexcept {
		auto& cx = m_field.cam_x();
		auto& cy = m_field.cam_y();
		cx.position = x < cx.min_pos ? cx.min_pos : (x > cx.max_pos ? cx.max_pos : x);
		cy.position = y < cy.min_pos ? cy.min_pos : (y > cy.max_pos ? cy.max_pos : y);
	}

	/// Publica los placements de sprites HW del frame (lista **ordenada por `vstart`** no
	/// decreciente, contrato del compositor; el `SpriteDirector` ya la ordena). El `Span` es una
	/// vista no propietaria: el buffer debe sobrevivir hasta el siguiente `set_sprite_placements`.
	void set_sprite_placements(eng::Span<const eng::graphics::HwSpritePlacement> placements) noexcept {
		m_placements = placements;
	}

	/// **Contrato de host de `SpriteDirectorPass`**: contexto de emisión de actores. El
	/// `display_top` es el borde superior visible del display PAL (`kPalVisibleFirstLine`);
	/// la cámara del contexto es 0 porque el juego coloca posiciones ya en pantalla.
	[[nodiscard]] eng::scene::ActorEmitContext sprite_context() const noexcept { return m_sprite_ctx; }
	/// Acepta el plan de BOB/CPU de la pasada de sprites. **La capa solo publica sprites HW**:
	/// los trabajos BOB/CPU del plan no se ejecutan (un juego que degrade actores a BOB/CPU debe
	/// usar una escena con `FramePlan` propio, p. ej. `DpfWorld`); se conserva la referencia
	/// para telemetría/escape y no altera la copperlist.
	void attach_sprite_plan(eng::graphics::FramePlan& plan) noexcept { m_attached_plan = plan; }
	/// Plan de BOB/CPU adjuntado por la última pasada (puede ser nulo); solo lectura/escape.
	[[nodiscard]] eng::Ref<const eng::graphics::FramePlan> attached_sprite_plan() const noexcept {
		return m_attached_plan;
	}

	/// **Arranque** (lo llama `App::add_scroll_layer`): reserva bitmap del mundo y, si está
	/// habilitado, el lienzo HUD en Chip; inicializa el compositor y **toma el display** con la
	/// primera copperlist (doble buffer). `false` si la configuración no es válida o no cabe.
	[[nodiscard]] bool begin(MemoryManager& memory, Backend& backend) override {
		if (m_ready) return true;
		m_sprite_ctx = {};
		m_sprite_ctx.display_top = eng::copper::kPalVisibleFirstLine;
		if (m_cfg.world_w == 0u || m_cfg.world_h == 0u || m_cfg.world_w < m_cfg.view_w ||
		    m_cfg.world_h < m_cfg.view_h || m_cfg.view_w == 0u || m_cfg.view_h == 0u ||
		    m_cfg.planes == 0u || m_cfg.planes > 6u || m_cfg.palette.empty()) {
			return false;
		}
		FlatScrollConfig field_cfg {};
		field_cfg.world_w = m_cfg.world_w;
		field_cfg.world_h = m_cfg.world_h;
		field_cfg.view_w = m_cfg.view_w;
		field_cfg.view_h = m_cfg.view_h;
		field_cfg.planes = m_cfg.planes;
		field_cfg.fetch_bytes = m_cfg.fetch_bytes;
		if (!m_field.begin(memory, field_cfg)) {
			return false;
		}
		if (m_hud_cfg.enabled) {
			const eng::hud::HudStripConfig& hc = m_hud_cfg.strip;
			if (hc.width == 0u || hc.height == 0u || hc.planes != m_cfg.planes ||
			    m_hud_cfg.palette.empty()) {
				return false;
			}
			// Layout interleaved por filas (mismo `row_bytes` que el campo si comparten ancho):
			// `CanvasPlayfield::bind` exige `(width/8 & ~1) * planes * height` bytes.
			const eng::u16 row = static_cast<eng::u16>((hc.width / 8u) & ~1u);
			if (row == 0u) return false;
			const eng::u32 bytes = static_cast<eng::u32>(row) * hc.planes * hc.height;
			m_hud_block = memory.chip().template reserve<eng::PlaneTag>(bytes, 16u);
			if (!m_hud_block.valid() || !m_hud.bind(m_hud_block, hc)) {
				return false;
			}
			m_hud_bound = true;
		}
		XlimitedDisplayComposer::Config comp_cfg {};
		comp_cfg.palette = m_cfg.palette;
		comp_cfg.copper_bytes = m_cfg.copper_bytes;
		comp_cfg.planes = m_cfg.planes;
		comp_cfg.ddfstrt = 0x0030u; // corkscrew/scroll fino: fetch 42 B/fila
		comp_cfg.ddfstop = 0x00d0u;
		if (!m_comp.init(memory, comp_cfg)) {
			return false;
		}
		m_comp.set_sprite_placements(m_placements);
		if (!compose_current()) {
			return false;
		}
		m_comp.takeover(backend);
		m_ready = true;
		return true;
	}

	/// **Un frame** (lo llama el `App` tras el `update`): publica los placements vigentes y
	/// compone/instala la copperlist. Camino caliente: `patch()` de punteros + sprites.
	void frame(Backend& backend) override {
		if (!m_ready) return;
		m_comp.set_sprite_placements(m_placements);
		if (compose_current()) {
			m_comp.install(backend);
		}
	}

	/// Contadores de depuración del compositor (parcheos y emisiones completas).
	[[nodiscard]] eng::u32 debug_patch_hits() const noexcept { return m_comp.debug_patch_hits(); }
	[[nodiscard]] eng::u32 debug_full_emits() const noexcept { return m_comp.debug_full_emits(); }

private:
	/// Compone la copperlist inactiva con la vista actual y el overlay HUD si está ligado.
	[[nodiscard]] bool compose_current() noexcept {
		if (m_hud_bound) {
			XlimitedDisplayComposer::OverlayZone hud {};
			hud.view = m_hud.canvas().hardware_view();
			hud.palette = m_hud_cfg.palette;
			// Colores a emitir al split: 2^planes (OCS admite hasta 32 registros).
			hud.palette_colors = m_cfg.planes >= 5u ? 32u : static_cast<eng::u8>(1u << m_cfg.planes);
			return m_comp.compose(m_field.hardware_view(), &hud);
		}
		return m_comp.compose(m_field.hardware_view());
	}

	FlatScrollLayerConfig m_cfg {};
	FlatScrollHudConfig m_hud_cfg {};
	FlatScrollPlayfield m_field {};
	XlimitedDisplayComposer m_comp {};
	eng::hud::HudStrip m_hud {};
	eng::Block<eng::PlaneTag> m_hud_block {};
	eng::Span<const eng::graphics::HwSpritePlacement> m_placements {};
	eng::scene::ActorEmitContext m_sprite_ctx {};
	eng::Ref<const eng::graphics::FramePlan> m_attached_plan {}; ///< plan BOB/CPU de la pasada (no ejecutado)
	bool m_hud_bound = false;
	bool m_ready = false;
};

} // namespace eng::playfield
