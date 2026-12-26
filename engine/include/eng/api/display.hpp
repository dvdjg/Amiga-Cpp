#pragma once

/// \file display.hpp
/// **Descripción declarativa del display** del juego (`eng::GameDisplay`) y su traducción a los
/// contratos internos de composición y de bus (`scene_resources`/`bus_budget_input`). Es lo que el
/// juego declara (geometría, paleta, intenciones de Copper, presupuesto de bus) sin nombrar
/// registros; `App::start()` lo consume. Se separa de `api/game.hpp` para mantener la fachada
/// compacta.
///
/// Ver `docs/engine/architecture/DISPLAY_COMPOSITION.md` y `docs/engine/architecture/BUS_BUDGET.md`.

#include <eng/core/types/box.hpp>
#include <eng/core/types/domains.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/graphics/composition/compose.hpp>
#include <eng/graphics/copper/plan.hpp>
#include <eng/graphics/palette32.hpp>
#include <eng/hw/bus_budget.hpp>
#include <eng/scene/world.hpp>

namespace eng {

/// **Perfil de display por defecto**: OCS/A500, el modo validado por el camino de juego. Un juego
/// puede declarar `GameDisplay::limits = aga_a1200` cuando su escena AGA esté validada en el runner
/// A1200; no se activa por target de compilación para no cambiar el comportamiento de un binario
/// 68020 que todavía use un display OCS. El perfil decide los límites de `App::start` (planos, DPF,
/// fetch, registros válidos) y el preflight de bus (OCS/A500; el modelo A1200 es deuda declarada).
[[nodiscard]] constexpr graphics::composition::DisplayLimits default_display_limits() noexcept {
	return graphics::composition::ocs_a500;
}

/// Descripción declarativa del display que `App::start()` compone y posee.
struct GameDisplay {
	static constexpr u8 kMaxColorDepth = 8u;
	static constexpr u8 kWorldLayerCapacity = scene::kDefaultWorldLayerCapacity;
	static constexpr u16 kPaletteEntries = eng::kPaletteEntries;
	static constexpr u8 kDefaultColorDepth = 4u;
	static constexpr u8 kDefaultBufferCount = 1u;
	static constexpr u16 kDefaultWidth = 320u;
	static constexpr u16 kDefaultHeight = 256u;
	u16 width = kDefaultWidth;
	u16 height = kDefaultHeight;
	u8 color_depth = kDefaultColorDepth;
	u8 buffers = kDefaultBufferCount;
	graphics::PlaneLayout layout = graphics::PlaneLayout::Contiguous;
	/// **Perfil de hardware** que valida `App::start()` (por defecto OCS/A500, el camino validado).
	/// Declarar `aga_a1200` habilita planos/DPF/fetch AGA cuando la escena se valide en el runner
	/// A1200; el preflight de bus sigue siendo el modelo OCS/A500 (deuda declarada).
	graphics::composition::DisplayLimits limits = default_display_limits();
	Palette32 palette = kBlackPalette;
	/// **Efectos de fondo portables** (opcional): el juego pide el efecto en vocabulario de
	/// dominio (`eng::BackgroundGradient`) y el core decide cómo materializarlo en la máquina
	/// (paleta por línea/raster, bandas, CPU…). No nombra chipset ni registros.
	eng::Span<const BackgroundGradient> gradients {};
	/// **Intenciones de raster internas** (escape S/P para demos de bajo nivel): el juego D usa
	/// `gradients`; `App::start()` materializa ambas fuentes en la lista de display.
	eng::Span<const graphics::CopperIntent> intents {};
	/// **Presupuesto de bus declarado** (opcional, `eng/hw/bus_budget.hpp`): si el juego declara
	/// franjas/Blitter/Copper/CPU, `App::start()` lo comprueba y **falla rápido** si la escena no
	/// cabe en el bus del A500. Con `bands_count == 0` se usa una franja derivada del display
	/// (ancho/alto/planos) para no aceptar a ciegas un modo que ya satura.
	hw::BusBudgetInput bus {};
	/// **Puntero de ratón por sprite de hardware** (`eng::ui::Pointer`): `App::start()` reserva
	/// la estructura DMA en Chip RAM, compone la etapa de Copper (`SPR0PT` + `SPREN`) y lo expone
	/// con `App::cursor()`. Usa los colores 16/17 de la paleta (cuerpo/contorno del sprite 0).
	bool hardware_cursor = false;
	/// **Identidad D del juego** para el overlay de depuración del host (AGENTS §0): nombre,
	/// número de juego y versión mayor/menor; el motor compone nombre + número + versión +
	/// contador de frames + fps sin que el juego nombre la capa de depuración. Valores por
	/// defecto vacíos (overlay sin identidad si no se declara).
	const char* name = "";
	u16 number = 0u;        ///< número de juego/demo (p. ej. 700); 0 = sin número.
	u16 version_major = 1u; ///< versión mayor mostrada en el overlay.
	u16 version_minor = 0u; ///< versión menor mostrada en el overlay.
};

/// Motivo por el que no pudo prepararse el display propio de `App`.
enum class StartError : u8 {
	AlreadyStarted,
	MemoryUnavailable,
	InvalidDisplay,
	OutOfMemory,
	CompositionFailed,
	BusOverBudget, ///< la escena no cabe en el presupuesto de bus declarado (`GameDisplay::bus`)
};

/// Recursos de escena (`SceneResources`) derivados de un `GameDisplay`: geometría planar
/// (`width`×`height`×`color_depth`), número de buffers y layout de planos.
/// \param d  descripción del display.
/// \return los `SceneResources` equivalentes (para `composition::compose`).
[[nodiscard]] inline graphics::composition::SceneResources scene_resources(const GameDisplay& d) noexcept {
	auto resources = graphics::composition::planar(d.width, d.height, d.color_depth);
	resources.buffers = d.buffers;
	resources.layout = d.layout;
	return resources;
}

/// Entrada del presupuesto de bus: la declarada por el juego, o **una franja derivada del
/// display** si no declaró ninguna, para no aceptar a ciegas un modo que ya satura el bus.
/// \param d  descripción del display.
/// \return la entrada del presupuesto de bus (la declarada, o una franja derivada del display).
[[nodiscard]] inline hw::BusBudgetInput bus_budget_input(const GameDisplay& d) noexcept {
	hw::BusBudgetInput in = d.bus;
	if (in.bands_count == 0u) {
		in.bands_count = 1u;
		in.bands[0] = hw::BusBand {};
		in.bands[0].height = d.height;
		in.bands[0].width = d.width;
		in.bands[0].bitplanes = d.color_depth;
		in.bands[0].hires = d.width >= 640u;
	}
	return in;
}

} // namespace eng
