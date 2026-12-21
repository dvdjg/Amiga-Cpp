// Demo 226: shooter G2.1 sobre sprites hardware + plasma OCS.
// Lanzar:
//   bash ./tools/build/build-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --release && bash ./tools/run/run-demo.sh demos/techniques/amiga/sprites/226_hw_sprite_shmup_showcase --keep-running
//
// 8 canales de sprite hardware (nave 4 planos attached + 6 sprites simples), campo de
// estrellas y plasma de 4 planos generados una sola vez en Chip, y paleta ciclada por
// CPU/Copper. Sin trabajos de Blitter por frame: el presupuesto es DMA de sprites +
// Copper + CPU de logica.

#include <eng/api/api.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>
#include <eng/graphics/copper/scheduler.hpp>
#include <eng/graphics/sprite_manager.hpp>
#include <eng/platform/amiga/entry.hpp>

namespace {

namespace scene = eng::scene;

constexpr eng::u16 kBytesPerRow = 40u;
constexpr eng::u8 kPlanes = 2u;
constexpr eng::u8 kSprites = 8u;
constexpr eng::u16 kTile = 16u;
constexpr eng::u16 kSpriteWords = 16384u;
constexpr eng::u16 kCookedWords = 8192u;
constexpr eng::u32 kReadyDetail = 0x00022600u;

static_assert(eng::graphics::sprite_vstart_in_range(191u, kTile, eng::copper::kPalVisibleFirstLine),
	      "el sprite mas bajo de la demo debe caber en el contador vertical OCS");
static_assert(!eng::graphics::sprite_vstart_in_range(197u, kTile, eng::copper::kPalVisibleFirstLine),
	      "el limite conocido debe rechazarse en compilacion");

const char* const kPlayerRows[16] = {
	"00000001", "00000012", "00000012", "00000123",
	"00000123", "00000123", "00001234", "00001234",
	"10000123", "21000123", "32100123", "43210123",
	"43210123", "32100123", "00000123", "00000012",
};
const char* const kEnemyRows[16] = {
	"00000000", "10000000", "21000000", "32100000",
	"43200000", "54300001", "65400012", "76500123",
	"76500234", "65400123", "54300012", "43200001",
	"32100000", "21000000", "10000000", "00000000",
};
const char* const kBulletRows[16] = {
	"00000000", "00000000", "00000000", "00000000",
	"00000001", "00000001", "00000002", "00000002",
	"00000002", "00000002", "00000001", "00000001",
	"00000000", "00000000", "00000000", "00000000",
};

struct SpriteShowcase {
	static constexpr eng::SineTable<64, 64> m_sin {};

	struct Bullet { eng::s16 x = 0; eng::s16 y = 0; };

	void init(auto& app) {
		auto backend = app.device();
		m_bitplane_block = backend.memory_manager().chip().template reserve<eng::PlaneTag>(
			kBytesPerRow * 256u * kPlanes, 16u);
		m_sprite_block = backend.memory_manager().chip().template reserve<eng::SpriteTag>(
			static_cast<eng::u32>(kSpriteWords) * 2u, 16u);
		m_cooked_block = backend.memory_manager().chip().template reserve<eng::SpriteTag>(
			static_cast<eng::u32>(kCookedWords) * 2u, 16u);
		m_copper_block = backend.memory_manager().chip().template reserve<eng::CopperTag>(8192u, 16u);
		if (!m_bitplane_block.valid() || !m_sprite_block.valid() ||
		    !m_cooked_block.valid() || !m_copper_block.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		build_bitmap();
		build_art();
		m_target = eng::graphics::make_bob_target(
			m_bitplane_block.mem_view_chip(), kBytesPerRow, 256u, kPlanes,
			eng::graphics::BobLayout::Planar);
		m_dir.set_cooked_pool(m_cooked_block.mem_view_chip());
		m_dir.set_budget(scene::SpriteBudget::from_blit_limits(m_frame_plan.blit_budget_limits()));
		m_ctx.targets = eng::Span<const eng::graphics::BobTarget> {&m_target, 1u};
		m_ctx.display_top = eng::copper::kPalVisibleFirstLine;
		update_palette(0u);
		if (!build_entities() || !build_frame(backend)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		if (!backend.takeover_copper(m_copper_view)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Display);
			return;
		}
		m_hud_stats << "HWSPR 8CH";
		eng::amiga::mark_ready(kReadyDetail);
	}

	void update(auto& app) {
		const eng::u16 t = static_cast<eng::u16>(app.frame());
		const eng::s16 px = static_cast<eng::s16>(160 + (m_sin[t & 63u] * 92) / 64);
		const eng::s16 py = static_cast<eng::s16>(188 + (m_sin[(t * 2u) & 63u] * 3) / 64);
		m_dir.tick(1u);
		move_actor(m_player, px, py);
		for (eng::u8 i = 0u; i < 2u; ++i) {
			const eng::u16 ph = static_cast<eng::u16>((t + i * 32u) & 63u);
			const eng::s16 ex = static_cast<eng::s16>(160 + (m_sin[ph] * 120) / 64);
			const eng::s16 ey = static_cast<eng::s16>((t * 2u + i * 120u) % 192u);
			move_actor(m_enemies[i], ex, ey);
		}
		for (eng::u8 i = 0u; i < 2u; ++i) {
			Bullet& b = m_bullets[i];
			b.y = static_cast<eng::s16>(b.y - 7);
			if (b.y < 4) {
				b.y = 176;
				b.x = static_cast<eng::s16>(px + (i == 0u ? -8 : 8));
			}
			move_actor(m_bullet_ids[i], b.x, b.y);
		}
		update_palette(t);
		m_refreshed = m_dir.refresh_positions(m_ctx);
		auto backend = app.device();
		if (build_frame(backend)) {
			backend.commit_copper(m_copper_view);
			++m_frame_counter;
		}
		m_host_hud.draw(app.debug(), "226 HW SPRITE SHOWCASE",
				eng::debug::Version {1u, 0u}, m_frame_counter,
				eng::debug::prof_clock(), m_hud_stats.c_str());
	}

	void render(auto& app) { (void)app; }

private:
	static constexpr eng::u8 hex_digit(char c) noexcept {
		return static_cast<eng::u8>(c >= 'A' ? (c - 'A' + 10) : (c - '0'));
	}

	void build_art() {
		eng::u16* const words = m_sprite_block.view.as_words().data();
		m_visuals[0] = eng::graphics::Visual {};
		m_visuals[0].pixels = eng::Span<const eng::u16> {words, 64u};
		m_visuals[0].w = kTile; m_visuals[0].h = kTile; m_visuals[0].bitplanes = 4u;
		m_visuals[0].layout = eng::graphics::VisualLayout::PlanarContiguous;
		build_sprite(words, kPlayerRows, 4u);
		m_visuals[1] = m_visuals[0];
		m_visuals[1].pixels = eng::Span<const eng::u16> {words + 64u, 64u};
		build_sprite(words + 64u, kEnemyRows, 4u);
		m_visuals[2] = m_visuals[0];
		m_visuals[2].pixels = eng::Span<const eng::u16> {words + 128u, 32u};
		m_visuals[2].bitplanes = 2u;
		build_sprite(words + 128u, kBulletRows, 2u);
		auto& assets = m_dir.assets();
		for (eng::u8 v = 0u; v < 3u; ++v) m_visual_ids[v] = assets.add_visual(m_visuals[v]);
	}

	static void build_sprite(eng::u16* dst, const char* const* rows, eng::u8 planes) {
		for (eng::u16 y = 0u; y < kTile; ++y) {
			eng::u16 bits[4] {};
			for (eng::u16 x = 0u; x < kTile; ++x) {
				const eng::u16 src = (x < 8u) ? x : static_cast<eng::u16>(15u - x);
				const eng::u8 color = hex_digit(rows[y][src]);
				const eng::u16 bit = static_cast<eng::u16>(0x8000u >> x);
				for (eng::u8 pl = 0u; pl < planes; ++pl) {
					if ((color & static_cast<eng::u8>(1u << pl)) != 0u) bits[pl] = static_cast<eng::u16>(bits[pl] | bit);
				}
			}
			// Attached (4 planos) usa planos contiguos [p*h+y]; el sprite simple (2 planos)
			// usa DAT/DATB intercalados por linea [y*2+p].
			for (eng::u8 pl = 0u; pl < planes; ++pl) {
				if (planes == 4u) dst[pl * kTile + y] = bits[pl];
				else dst[y * planes + pl] = bits[pl];
			}
		}
	}

	void build_bitmap() {
		auto words = m_bitplane_block.view.as_words();
		words.fill(0u);
		constexpr eng::u16 kPlaneWords = kBytesPerRow * 256u / 2u;
		constexpr eng::u16 kRowWords = kBytesPerRow / 2u;
		static constexpr eng::u8 kBayer[4][4] = {
			{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5},
		};
		eng::u16* const base = words.data();
		for (eng::u16 y = 0u; y < 256u; ++y) {
			for (eng::u16 x = 0u; x < 320u; ++x) {
				const eng::u16 sa = static_cast<eng::u16>(((x >> 1) + (y >> 1)) & 63u);
				const eng::u16 sb = static_cast<eng::u16>(((x >> 2) + 40u + (y >> 2)) & 63u);
				const eng::u16 sc = static_cast<eng::u16>(((y >> 1) + 24u - (x >> 2)) & 63u);
				const eng::s16 v = static_cast<eng::s16>(128 + (m_sin[sa] * 2 + m_sin[sb] + m_sin[sc]) / 4);
				const eng::u8 lv = static_cast<eng::u8>((v * 2) >> 8);
				const eng::u8 frac = static_cast<eng::u8>((v * 2) & 255);
				const eng::u8 idx = static_cast<eng::u8>(lv + ((static_cast<eng::u16>(frac) * 16u >> 8) >
					static_cast<eng::u8>(kBayer[y & 3u][x & 3u]) ? 1u : 0u));
				const eng::u16 bit = static_cast<eng::u16>(0x8000u >> (x & 15u));
				for (eng::u8 pl = 0u; pl < kPlanes; ++pl) {
					if ((idx & static_cast<eng::u8>(1u << pl)) != 0u) {
						base[pl * kPlaneWords + y * kRowWords + (x >> 4)] =
							static_cast<eng::u16>(base[pl * kPlaneWords + y * kRowWords + (x >> 4)] | bit);
					}
				}
			}
		}
		eng::u32 rng = 0x1234567u;
		for (eng::u16 i = 0u; i < 140u; ++i) {
			rng = rng * 1103515245u + 12345u;
			const eng::u16 x = static_cast<eng::u16>((rng >> 16) % 318u) + 1u;
			rng = rng * 1103515245u + 12345u;
			const eng::u16 y = static_cast<eng::u16>((rng >> 16) % 254u) + 1u;
			base[y * kRowWords + (x >> 4)] = static_cast<eng::u16>(
				base[y * kRowWords + (x >> 4)] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
			base[kPlaneWords + y * kRowWords + (x >> 4)] = static_cast<eng::u16>(
				base[kPlaneWords + y * kRowWords + (x >> 4)] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
			if ((i & 15u) == 0u) {
				base[kPlaneWords + (y - 1u) * kRowWords + (x >> 4)] = static_cast<eng::u16>(
					base[kPlaneWords + (y - 1u) * kRowWords + (x >> 4)] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
				base[kPlaneWords + (y + 1u) * kRowWords + (x >> 4)] = static_cast<eng::u16>(
					base[kPlaneWords + (y + 1u) * kRowWords + (x >> 4)] | static_cast<eng::u16>(0x8000u >> (x & 15u)));
			}
		}
	}

	void update_palette(eng::u16 t) {
		const eng::u16 phase = static_cast<eng::u16>((t >> 2) & 63u);
		const eng::u16 w = static_cast<eng::u16>((m_sin[phase] + 64) >> 3); // 0..16
		m_palette.color[0] = 0x012u;
		m_palette.color[1] = static_cast<eng::u16>(0x013u + ((w >> 3) & 3u));
		m_palette.color[2] = static_cast<eng::u16>(0x135u + ((w >> 3) & 3u) * 0x10u);
		m_palette.color[3] = 0xfffu;
		static constexpr eng::u16 kSpriteRamp[15] = {
			0xfffu, 0x9ffu, 0x5dfu, 0x45bu, 0x64fu, 0x83fu, 0xd4fu,
			0xfb4u, 0xff3u, 0xaf3u, 0x5f4u, 0x4f8u, 0xf54u, 0xaaau, 0xdddu,
		};
		for (eng::u8 i = 0u; i < 15u; ++i) {
			m_palette.color[17u + i] = kSpriteRamp[i];
		}
	}

	bool build_entities() {
		scene::SpriteDesc d {};
		d.hint.policy = scene::SpritePolicy::Sprite;
		d.transparency = scene::TransparencyMode::Opaque;
		d.background = scene::BackgroundPolicy::None;
		d.layout = eng::graphics::BobLayout::Planar;
		// Canales fijos: el reparto del allocator no reutiliza canales entre actores que
		// se cruzan, asi `refresh_positions()` mantiene el layout sin recomponer cada frame.
		d.x = 160; d.y = 188;
		d.hint.channel = 0u;
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[0]);
		m_player = m_dir.add(d);
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[1]);
		d.x = 80; d.y = 60; d.hint.channel = 2u; m_enemies[0] = m_dir.add(d);
		d.x = 240; d.y = 180; d.hint.channel = 4u; m_enemies[1] = m_dir.add(d);
		d.content = scene::SpriteVisualRef::simple(m_visual_ids[2]);
		for (eng::u8 i = 0u; i < 2u; ++i) {
			d.x = static_cast<eng::s16>(160 + (i == 0u ? -8 : 8));
			d.y = static_cast<eng::s16>(176 - i * 12);
			d.hint.channel = static_cast<eng::u8>(6u + i);
			m_bullets[i] = {d.x, d.y};
			m_bullet_ids[i] = m_dir.add(d);
		}
		return m_player.valid() && m_enemies[0].valid() && m_enemies[1].valid() &&
			m_bullet_ids[0].valid() && m_bullet_ids[1].valid();
	}

	void move_actor(scene::SpriteId id, eng::s16 x, eng::s16 y) {
		if (auto a = m_dir.actor(id)) {
			a->desc.x = static_cast<eng::s16>(x + eng::graphics::kSpriteScreenXOrigin);
			a->desc.y = y;
		}
	}

	bool build_frame(auto& backend) {
		eng::copper::SchedulerT<false> sched {m_copper_block};
		sched.emit_planes_display(eng::copper::kPalDiwStrt, eng::copper::kPalDiwStop,
					  eng::copper::kPalDdfStrt, eng::copper::kPalDdfStop, kBytesPerRow,
					  eng::graphics::composition::bplcon0_for(
						  eng::graphics::composition::SceneMode::Standard, kPlanes),
					  kPlanes, m_bitplane_block.mem_view_chip(), kBytesPerRow * 256u);
		sched.emit_palette(m_palette.color);
		sched.move(eng::copper::Register::DMACON,
			   static_cast<eng::u16>(eng::copper::DmaSetClear | eng::copper::DmaMaster |
						 eng::copper::DmaCopper | eng::copper::DmaBitplane |
						 eng::copper::DmaSprite));
		m_frame_plan.clear();
		if (!m_refreshed) m_report = m_dir.emit(m_frame_plan, m_ctx);
		m_refreshed = false;
		m_dir.present(sched, 32u);
		sched.end();
		m_copper_view = sched.chip_view();
		const bool ok = sched.ok();
		(void)backend.execute_frame_plan(m_frame_plan);
		return ok;
	}

	eng::Block<eng::PlaneTag> m_bitplane_block {};
	eng::Block<eng::SpriteTag> m_sprite_block {};
	eng::Block<eng::SpriteTag> m_cooked_block {};
	eng::Block<eng::CopperTag> m_copper_block {};
	eng::ChipView<eng::CopperTag> m_copper_view {};
	eng::graphics::BobTarget m_target {};
	eng::graphics::FramePlan m_frame_plan {};
	eng::Palette32 m_palette {};
	scene::SpriteDirector<8u, 8u, 4u, 4u, 64u, 8u> m_dir {};
	eng::graphics::Visual m_visuals[3] {};
	scene::VisualId m_visual_ids[3] {};
	scene::SpriteId m_player {};
	scene::SpriteId m_enemies[2] {};
	scene::SpriteId m_bullet_ids[2] {};
	Bullet m_bullets[2] {};
	scene::SpriteLoadReport m_report {};
	scene::ActorEmitContext m_ctx {};
	eng::debug::HostHud m_host_hud {};
	eng::util::TextLine<64> m_hud_stats {};
	eng::u32 m_frame_counter = 0u;
	bool m_refreshed = false;
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = 320u;
	display.height = 256u;
	display.color_depth = kPlanes;
	display.buffers = 1u;
	display.palette = eng::Palette32 {};
	constexpr eng::MemoryConfig memory {256u * 1024u, 16u * 1024u, 8u * 1024u, 0u};
	SpriteShowcase game {};
	return eng::amiga::run_demo(game, display, memory, eng::amiga::VblankWait::Active);
}
