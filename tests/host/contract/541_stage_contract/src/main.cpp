// ============================================================================
// Test HOST-541: contrato D de escenario (F0 del ROADMAP_DISPLAY_PORTABLE).
// ============================================================================
//
// Comprueba en compilación (sin implementación de `ScrollStageHost`, que aporta F1):
//  - `eng::StageSurface` es un tipo de valor nuevo con reglas de validez propias
//    (ancho múltiplo de 16, alto > 0 y al menos un plano), distinto de `Screen`;
//  - `eng::run_stage_game(game, display)` existe con la firma acordada y devuelve `int`;
//  - `eng::run_game(game, display)` conserva su firma (convivencia de ambos arranques D);
//  - el vocabulario de intención (`BackgroundLayer`/`resolve_background_layer`) sigue
//    siendo puro y resuelve una capa inválida como `None` sin backend.
//
// No llama a `run_stage_game`: la declaración de F0 no tiene definición hasta F1; el
// gate es de compilación de firmas (`requires`) y de reglas del tipo de superficie.
//
//   bash tools/run-host-tests.sh tests/host/contract/541_stage_contract
#include <eng/api/game_api.hpp>

#include <concepts>
#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		++failures;
		std::printf("FAIL: %s\n", what);
	}
}

/// Juegos mínimos para consultar las firmas de arranque sin construir un host real.
struct PlanarDemo {};

} // namespace

// `StageSurface` es un tipo de valor con la misma regla de alineación que `BackgroundLayer`:
// una ventana que el motor no puede copiar/desplazar alineada a palabra no es representable.
static_assert(!eng::StageSurface {}.valid(), "StageSurface por defecto no es valida");
static_assert(eng::StageSurface {320u, 256u, 0, 0, 4u}.valid(), "320x256x4 es una ventana valida");
static_assert(eng::StageSurface {320u, 208u, 16, 8, 2u}.valid(), "ventana con camara es valida");
static_assert(!eng::StageSurface {300u, 256u, 0, 0, 4u}.valid(), "ancho no multiple de 16 no es valido");
static_assert(!eng::StageSurface {0u, 256u, 0, 0, 4u}.valid(), "ancho cero no es valido");
static_assert(!eng::StageSurface {320u, 0u, 0, 0, 4u}.valid(), "alto cero no es valido");
static_assert(!eng::StageSurface {320u, 256u, 0, 0, 0u}.valid(), "sin planos no es valido");

// Firma de `run_stage_game`: mismo arranque declarativo que `run_game` (`Game&`,
// `const GameDisplay&`) y código de salida `int` para el `main`.
static_assert(requires(PlanarDemo& g, const eng::GameDisplay& d) {
	{ eng::run_stage_game(g, d) } -> std::same_as<int>;
}, "run_stage_game(game, display) debe existir y devolver int");
static_assert(requires(PlanarDemo& g, const eng::GameDisplay& d) {
	{ eng::run_game(g, d) } -> std::same_as<int>;
}, "run_game(game, display) conserva su firma");

// `StageSurface` no reutiliza `Screen`: son tipos distintos (no se mezcla el sustrato planar
// con el del escenario de scroll).
static_assert(!std::same_as<eng::StageSurface, eng::Screen>,
	      "StageSurface no debe ser un alias de Screen");

// El resolvedor portable sigue siendo constexpr y seguro sin backend: una capa sin bitmap
// válido se omite (`None`) aunque el frontend declare scroll hardware o framebuffer.
static_assert([] {
	const eng::BackgroundLayer layer {};
	const eng::EffectCaps caps {.palette_patch = true, .hardware_scroll = true,
				    .framebuffer = true};
	return eng::resolve_background_layer(layer, caps, 4u).strategy ==
	       eng::BackgroundStrategy::None;
}(), "BackgroundLayer invalida se resuelve como None");

int main() {
	const eng::StageSurface surface {320u, 208u, 16, 0, 4u};
	check(surface.valid(), "StageSurface valida");
	check(surface.width == 320u && surface.height == 208u, "ventana visible en pixeles");
	check(surface.camera_x == 16 && surface.camera_y == 0, "camara en pixeles de mundo");
	check(surface.planes == 4u, "planos del campo visible");

	const eng::StageSurface empty {};
	check(!empty.valid(), "StageSurface vacia");
	check(empty.width == 0u && empty.height == 0u && empty.planes == 0u,
	      "StageSurface vacia es determinista");

	if (failures == 0) {
		std::printf("OK: contrato D de escenario (StageSurface/run_stage_game) validado.\n");
		return 0;
	}
	std::printf("FAIL: %d comprobaciones\n", failures);
	return 1;
}
