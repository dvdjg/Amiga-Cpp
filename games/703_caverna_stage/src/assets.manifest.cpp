// GENERADO por `tools/assets/gen-manifest.mjs` desde `assets.manifest.json` (--boot-cpp).
// Unidad de bootstrap del manifiesto (fuera de la lógica D): registra los assets en el `Assets`
// del backend mediante el gancho débil que `eng::run_game` llama antes de `init` (GAP-021).
// NO EDITAR A MANO: cambia el JSON y regenera.

// Workaround GCC 15.2 m68k -O2 (DT-057): -ftree-sra miscompila las funciones inline de
// `eng/core/types/typed.hpp` al registrar el manifiesto (la tabla pierde sprites). Se
// desactiva SRA solo en esta unidad de bootstrap; el resto del build sigue a -O2.
#pragma GCC optimize("no-tree-sra")

#include <eng/api/assets.hpp>

#include "assets.manifest.hpp"

extern "C" bool eng_game_register_assets(void* assets) {
	return caverna_stage_assets::register_assets(*static_cast<eng::Assets*>(assets));
}
