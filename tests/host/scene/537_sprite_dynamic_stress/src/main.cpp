// ============================================================================
// Test HOST-537: ciclo de vida dinamico de actores (J0) en `SpriteDirector`.
// ============================================================================
//
// Estrés determinista del camino canonico de alta/baja de actores: 2 actores
// persistentes *attached* (4 canales) + un anillo de 3 proyectiles simples que se
// dan de alta y baja 200 veces con `add`/`remove`, reemitiendo la estructura
// (como hace `SpriteDirectorPass` al recibir `request_emit`). Comprueba:
//   - el id borrado queda invalido (handle generacional) y `remove` dos veces es
//     false;
//   - cada emision es `ok`, sin truncar, con el numero exacto de placements y
//     canales unicos <= 8;
//   - los canales se reutilizan entre altas (no se agotan);
//   - el camino rapido `refresh_positions` sigue siendo `true` cuando no cambia la
//     estructura (mover posiciones no reemite).
//
//   bash tools/run-host-tests.sh tests/host/scene/537_sprite_dynamic_stress

#include <cstdio>

#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/sprite_writer.hpp>
#include <eng/memory/memory_manager.hpp>
#include <eng/scene/sprite_director.hpp>

namespace {

int g_fail = 0;

#define CHECK(cond)                                                       \
	do {                                                                  \
		if (!(cond)) {                                                     \
			std::printf("  [FAIL] %s (linea %d)\n", #cond, __LINE__);      \
			++g_fail;                                                      \
		}                                                                 \
	} while (0)

alignas(16) eng::u8 g_chip[32u * 1024u];
alignas(16) eng::u16 g_pixels_attached[64u] {};
alignas(16) eng::u16 g_pixels_simple[32u] {};

eng::graphics::Visual make_visual(eng::u16* pixels, eng::u16 words, eng::u8 planes) {
	eng::graphics::Visual v {};
	v.pixels = eng::Span<const eng::u16> {pixels, words};
	v.w = 16u;
	v.h = 16u;
	v.bitplanes = planes;
	v.frame_count = 1u;
	v.frame_stride = 0u;
	v.layout = planes == 4u ? eng::graphics::VisualLayout::PlanarContiguous
				: eng::graphics::VisualLayout::InterleavedDma;
	return v;
}

} // namespace

int main() {
	eng::MemoryManager mem;
	mem.configure(g_chip, sizeof(g_chip), nullptr, 0u, nullptr, 0u, 16u);
	auto cooked = mem.chip().reserve<eng::SpriteTag>(4096u, 16u);
	CHECK(cooked.valid());

	// 2 attached (2 canales cada uno = 4) + 3 simples (1 cada uno) = 7 canales <= 8.
	using Director = eng::scene::SpriteDirector<8u, 8u, 1u, 1u, 24u, 4u>;
	Director dir {};
	dir.set_cooked_pool(cooked.mem_view());

	const auto id_att = dir.add_visual(make_visual(g_pixels_attached, 64u, 4u));
	const auto id_simple = dir.add_visual(make_visual(g_pixels_simple, 32u, 2u));
	CHECK(id_att.valid() && id_simple.valid());
	const bool att_is_pair =
		eng::graphics::visual_is_attached_pair(make_visual(g_pixels_attached, 64u, 4u));
	CHECK(att_is_pair);

	eng::scene::SpriteDesc base {};
	base.hint.policy = eng::scene::SpritePolicy::Sprite;
	base.transparency = eng::scene::TransparencyMode::Opaque;
	base.background = eng::scene::BackgroundPolicy::None;
	base.layout = eng::graphics::BobLayout::Planar;

	// Persistentes: 2 pares attached en zonas verticales distantes (no multiplexan).
	eng::scene::SpriteDesc da = base;
	da.content = eng::scene::SpriteVisualRef::simple(id_att);
	da.x = 40; da.y = 48;
	const auto hero0 = dir.add(da);
	da.x = 120; da.y = 160;
	const auto hero1 = dir.add(da);
	CHECK(hero0.valid() && hero1.valid());

	eng::scene::ActorEmitContext ctx {};
	ctx.display_top = 0x2cu; // 44: borde visible PAL
	eng::graphics::FramePlan plan {};

	// Emision inicial: 2 pares = 4 placements.
	plan.clear();
	auto r = dir.emit(plan, ctx);
	CHECK(r.ok);
	CHECK(dir.placements().size() == 4u);

	// Anillo de 3 proyectiles simples en la franja y=100..110 (canales libres 4..7).
	eng::scene::SpriteId bullets[3] {};
	eng::s16 bullet_y[3] {100, 104, 108};
	eng::u16 reuses = 0u;
	eng::u16 emits = 0u;
	eng::u16 max_channels = 0u;
	eng::u16 last_channels = 0u;
	for (eng::u16 iter = 0u; iter < 200u; ++iter) {
		const eng::u8 slot = static_cast<eng::u8>(iter % 3u);
		if (bullets[slot].valid()) {
			CHECK(dir.remove(bullets[slot]));
			CHECK(!dir.remove(bullets[slot])); // doble baja rechazada
			CHECK(!dir.actor(bullets[slot]).valid());
			bullets[slot] = {};
			++reuses;
		}
		eng::scene::SpriteDesc db = base;
		db.content = eng::scene::SpriteVisualRef::simple(id_simple);
		db.x = static_cast<eng::s16>(20u + (iter % 12u) * 16u);
		db.y = bullet_y[slot];
		bullets[slot] = dir.add(db);
		CHECK(bullets[slot].valid());
		const eng::u8 active = static_cast<eng::u8>(iter < 3u ? iter + 1u : 3u);
		plan.clear();
		r = dir.emit(plan, ctx);
		CHECK(r.ok);
		++emits;
		// 4 placements de los pares + 1 por proyectil simple activo.
		CHECK(dir.placements().size() == static_cast<eng::usize>(4u + active));
		// Todos los placements apuntan a canales fisicos validos (0..7). El allocator
		// puede multiplexar verticalmente un mismo canal en franjas disjuntas, asi que
		// se cuenta el maximo de canales unicos usados (el limite hardware es 8).
		eng::u16 mask = 0u;
		bool invalid_channel = false;
		for (eng::usize i = 0u; i < dir.placements().size(); ++i) {
			const auto& p = dir.placements()[i];
			if (p.channel >= 8u) { invalid_channel = true; break; }
			mask = static_cast<eng::u16>(mask | static_cast<eng::u16>(1u << p.channel));
		}
		CHECK(!invalid_channel);
		last_channels = 0u;
		for (eng::u8 c = 0u; c < 8u; ++c) {
			if ((mask & static_cast<eng::u16>(1u << c)) != 0u) ++last_channels;
		}
		if (last_channels > max_channels) max_channels = last_channels;
		CHECK(last_channels <= 8u);
		// Cada 8 altas: mover un actor persistente NO reemite; refresh_positions va bien
		// (el par attached puede recocinar su DATA por el cambio de fuente; sin diferir).
		if ((iter & 7u) == 0u) {
			CHECK(dir.set_position(hero0, static_cast<eng::s16>(40 + (iter % 5u) * 8u), 48));
			CHECK(dir.refresh_positions(ctx));
			CHECK(dir.last_data_deferred() == 0u);
		}
	}
	CHECK(reuses == 197u); // los 3 primeros ciclos crean el anillo; el resto lo reutiliza
	CHECK(emits == 200u);
	CHECK(max_channels >= 1u && max_channels <= 8u);
	CHECK(last_channels <= 8u);

	// Baja final de todo y emision vacia consistente.
	for (eng::scene::SpriteId& b : bullets) {
		if (b.valid()) {
			CHECK(dir.remove(b));
			b = {};
		}
	}
	CHECK(dir.remove(hero0));
	CHECK(dir.remove(hero1));
	CHECK(!dir.actor(hero0).valid() && !dir.actor(hero1).valid());
	plan.clear();
	r = dir.emit(plan, ctx);
	CHECK(r.ok);
	CHECK(dir.placements().empty());

	if (g_fail == 0) {
		std::printf("HOST-537 sprite_dynamic_stress: OK\n");
		return 0;
	}
	std::printf("HOST-537 sprite_dynamic_stress: %d fallos\n", g_fail);
	return 1;
}
