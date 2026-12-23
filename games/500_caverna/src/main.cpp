// Lanzar desde PowerShell con Git Bash:
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/build/build-demo.sh games/500_caverna --release
//   & 'C:\Program Files\Git\bin\bash.exe' ./tools/run/run-demo.sh games/500_caverna --config A500_release

// 500 Caverna: primer consumidor jugable de la fachada de juego. El juego declara un
// `eng::TilemapWorld` (planner §7: elige `Dpf`/`Single` y cámara desde el `ScenePlan`; BG con
// scroll + capa FG + actores) y lo registra/arranca con `world.begin(app, plan)`; el `App`
// conduce la capa y la pasada de sprites por frame. La lógica no ve `XlimitedScene`,
// `DpfWorld`, `FramePlan`, planos, Copper ni el backend.
//
// El arte es procedural y vive en `caverna_art.cpp`: este fichero solo contiene la
// lógica de juego (entrada, física, cámara, actores y HUD), que es lo que un lector
// debe poder copiar a su propio juego. La entrada llega por mensajes del mini-OS;
// el bucle no sondea registros.

#include <eng/api/budget.hpp>
#include <eng/api/debug.hpp>
#include <eng/api/game.hpp>
#include <eng/api/world.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/os/os.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/platform/amiga/input_poll.hpp>

#include "assets.manifest.hpp"
#include "caverna_art.hpp"

namespace {

namespace playfield = eng::playfield;

constexpr eng::u16 kTile = caverna_art::kTile;
constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 208u;
// El anillo necesita 2 tiles de staging para el walk horizontal: el copiado de
// cada columna escribe 16 filas de tile y las sobrantes deben caer fuera de la
// ventana visible. Con 208 (13 tiles) se veían como un bloque de terreno arriba.
constexpr eng::u16 kRingHeight = static_cast<eng::u16>(kHeight + 2u * kTile);
constexpr eng::u16 kMapWidth = caverna_art::kMapWidth;
constexpr eng::u16 kMapHeight = caverna_art::kMapHeight;
constexpr eng::u8 kPlanes = caverna_art::kPlanes;
constexpr eng::u16 kTilesetCount = 128u;

constexpr playfield::ScrollConsts kScroll {
	kTile, kTile, kRingHeight, static_cast<eng::u32>(kRingHeight) * kPlanes, kPlanes};
using MapView = eng::playfield::FixedTileLayerMap<kMapWidth>;

constexpr eng::u16 kSolidFirst = 2u;
constexpr eng::u16 kSolidLast = 13u;
constexpr eng::s16 kGravity = 1;
constexpr eng::s16 kJump = -8;
constexpr eng::s16 kPlayerSize = 16;
constexpr eng::u8 kActionJump = 0u;
constexpr eng::u16 kCoyoteFrames = 4u;
constexpr eng::u16 kJumpBufferFrames = 4u;
constexpr eng::s16 kMaxWalk = 2;

/// `true` si la celda bloquea al jugador. Los tiles 0/1 son decoración y los
/// 2..13 son el terreno y las plataformas del tileset.
bool tile_is_solid(eng::s32 tx, eng::s32 ty) {
	if (tx < 0 || ty < 0 || tx >= static_cast<eng::s32>(kMapWidth) ||
	    ty >= static_cast<eng::s32>(kMapHeight)) return true;
	const eng::u16 tile =
		caverna_art::map_cells()[static_cast<eng::u32>(ty) * kMapWidth +
					  static_cast<eng::u32>(tx)];
	return tile >= kSolidFirst && tile <= kSolidLast;
}

struct CavernaTileSolid {
	bool operator()(eng::s32 tx, eng::s32 ty) const noexcept { return tile_is_solid(tx, ty); }
};
using CavernaTileQuery = playfield::TileBoxQuery<CavernaTileSolid, kTile, kTile>;
constexpr CavernaTileQuery kTileQuery {
	.solid_tile = CavernaTileSolid {},
	.world_w = static_cast<eng::s32>(kMapWidth * kTile),
	.world_h = static_cast<eng::s32>(kMapHeight * kTile)};

constexpr eng::u8 kActorCount = 9u; // jugador + ocho enemigos
constexpr eng::u8 kMaxBullets = 6u;
constexpr eng::u8 kMaxSparks = 4u;
constexpr eng::u8 kBulletSpriteSlot = kActorCount; // slot de arte del proyectil
constexpr eng::u8 kAnimSlots = 2u; // dos frames de arte para el enemigo animado
constexpr eng::u8 kAnimFirstSlot = static_cast<eng::u8>(kActorCount + 1u);
constexpr eng::graphics::Frame kEnemyFrames[2] {
	{0u, 0u, 16u, 16u, 1u, 0u},
	{0u, 0u, 16u, 16u, 1u, 0u},
};
constexpr eng::s16 kBulletSpeed = 4;
constexpr eng::u16 kBulletLife = 40u;
/// El overlay de host se redibuja cada 128 frames (~2,6 s a 50 Hz): `HostHud::draw` cruza
/// a UaeLib del host y puede costar un VBlank si se llama a menudo (`host_hud.hpp`).
constexpr eng::u32 kHudDrawFrames = 128u;
/// El presupuesto se muestrea cada 8 frames (política low-latency de degradación).
constexpr eng::u32 kBudgetSampleMask = 7u;
#if defined(CAVERNA_STRESS) || defined(CAVERNA_AUDIO_GATE)
constexpr eng::u16 kEnemyRespawnFrames = 18u;
constexpr bool kStressAutoFire = true;
#else
constexpr eng::u16 kEnemyRespawnFrames = 60u;
constexpr bool kStressAutoFire = false;
#endif
constexpr eng::u32 kGateReadyDetail = 0xCA000001u;
constexpr eng::u32 kGateFailDetail = 0xCA000000u;
constexpr eng::u16 kGateMinHits = 2u;
constexpr eng::u16 kGateMinRespawns = 1u;
constexpr eng::u16 kGateMinReuses = 1u;
#ifdef CAVERNA_COLLISION_GATE
constexpr bool kCollisionGate = true;
#else
constexpr bool kCollisionGate = false;
#endif
#ifdef CAVERNA_AUDIO_GATE
constexpr bool kAudioGate = true;
#else
constexpr bool kAudioGate = false;
#endif
/// Gate de audio de juego (J2): detalle propio y minimos de evidencia observable.
constexpr eng::u32 kAudioGateReadyDetail = 0xCA000002u;
constexpr eng::u32 kAudioGateFailDetail = 0xCA000003u;
constexpr eng::u16 kAudioGateMinSfx = 2u;

struct CavernaGame {
	static constexpr eng::u8 kSpriteCount = static_cast<eng::u8>(kActorCount + 1u + kAnimSlots);
	static constexpr eng::u8 kVisualCount = static_cast<eng::u8>(kSpriteCount + 1u);
	static constexpr eng::u16 kSpriteBytes = 64u;
	// Fachada de juego: capa BG con scroll + capa FG + actores, todo conducido por el App.
	using World = eng::TilemapWorld<eng::amiga::AmigaBackend, MapView, kScroll,
					  static_cast<eng::u16>(kActorCount + kMaxBullets + kMaxSparks),
					  static_cast<eng::u16>(kVisualCount), 1u, 1u, 40u, 4u>;
	/// Observador del mundo que **posee el `App`** (`app.own_world<World>()`).
	eng::Ref<World> m_world {};
	eng::Block<eng::TileBankTag> m_xlim_bg {};
	eng::Block<eng::TileBankTag> m_xlim_fg {};
	eng::scene::KinematicBody m_player {.x = 152, .y = 112};
	eng::util::ActionBuffer<2> m_actions {};
	eng::util::FrameTimer m_coyote {};
	bool jump_prev = false;
	bool fire_prev = false;
	static constexpr eng::u8 kEnemyCount = 8u;
	eng::s16 enemy_x[kEnemyCount] {40, 88, 184, 232, 280, 336, 392, 440};
	eng::s16 enemy_y[kEnemyCount] {96, 72, 112, 80, 64, 120, 88, 104};
	eng::s16 enemy_base_y[kEnemyCount] {96, 72, 112, 80, 64, 120, 88, 104};
	eng::s8 enemy_dx[kEnemyCount] {2, -1, 2, -2, 1, -1, 2, -1};
	bool enemy_alive[kEnemyCount] {};
	eng::u16 enemy_respawn[kEnemyCount] {};
	eng::scene::SpriteId m_actor_ids[kActorCount] {};
	eng::scene::VisualId m_visuals[kSpriteCount] {};
	eng::scene::VisualId m_bullet_visual {};
	/// Visual de dos frames del enemigo 0: la cadencia la gobierna
	/// `ActorAnimationBudget` y el director solo cambia DATA cuando vence.
	eng::scene::VisualId m_anim_visual {};
	eng::graphics::Animation m_enemy_animation {
		eng::Span<const eng::graphics::Frame> {kEnemyFrames, 2u}, true};
	/// Un proyectil activo: handle del director, posición de mundo y vida en frames.
	struct Bullet {
		eng::scene::SpriteId id {};
		eng::s16 wx = 0;
		eng::s16 y = 0;
		eng::u16 life = 0;
	};
	Bullet m_bullets[kMaxBullets] {};
	eng::u8 m_next_bullet = 0u;
	struct Spark {
		eng::scene::SpriteId id {};
		eng::s16 wx = 0;
		eng::s16 y = 0;
		eng::s8 vx = 0;
		eng::s8 vy = 0;
		eng::u16 life = 0;
	};
	Spark m_sparks[kMaxSparks] {};
	eng::u8 m_next_spark = 0u;
	/// Política explícita de degradación del presupuesto. Se puede cambiar en el
	/// juego/escena sin tocar el HUD: arte/bob de enemigos y partículas decorativas.
	eng::BudgetDegradePolicy budget_policy {};
	eng::ActorAnimationBudget animation_budget {8u, 1u, 8u, 8u};
	eng::Span<eng::u16> m_sprite_words {};
	eng::s16 m_player_sx = -1;
	eng::s16 m_player_sy = -1;
	bool joy_left = false;
	bool joy_right = false;
	bool joy_up = false;
	bool joy_down = false;
	eng::u8 joy_fire = 0u;
	eng::u8 mouse_buttons = 0u;
	bool ready = false;
	bool budget_tight = false;
	eng::u16 m_hits = 0u;
	eng::u16 m_respawns = 0u;
	eng::u16 m_reuses = 0u;
	/// Disparos aceptados por la fachada de audio (`play_sfx >= 0`), evidencia del gate J2.
	eng::u16 m_sfx_ok = 0u;
	bool gate_done = false;

	[[nodiscard]] eng::s16 player_screen_x() const {
		const eng::s32 sx = static_cast<eng::s32>(m_player.x) - m_world->camera_x();
		if (sx < 0) return 0;
		if (sx > static_cast<eng::s32>(kWidth - kPlayerSize)) {
			return static_cast<eng::s16>(kWidth - kPlayerSize);
		}
		return static_cast<eng::s16>(sx);
	}

	[[nodiscard]] eng::s16 player_screen_y() const {
		const eng::s32 sy = static_cast<eng::s32>(m_player.y) - m_world->camera_y();
		if (sy < 0) return 0;
		if (sy > static_cast<eng::s32>(kHeight - kPlayerSize)) {
			return static_cast<eng::s16>(kHeight - kPlayerSize);
		}
		return static_cast<eng::s16>(sy);
	}

	[[nodiscard]] eng::s16 enemy_screen_x(eng::u8 i) const {
		return static_cast<eng::s16>(enemy_x[i] - m_world->camera_x());
	}

	[[nodiscard]] eng::s16 enemy_screen_y(eng::u8 i) const {
		return static_cast<eng::s16>(enemy_y[i] - m_world->camera_y());
	}

	void init_sprites() {
		m_sprite_words = m_world->sprite_words();
		m_sprite_words.fill(0u);
		// Slot 0: jugador; 1..8: los tres tipos de enemigo; 9: proyectil.
		for (eng::u8 slot = 0u; slot < kSpriteCount; ++slot) {
			const eng::u8 type = (slot == 0u)
				? 0u
				: ((slot < kActorCount) ? static_cast<eng::u8>(((slot - 1u) % 3u) + 1u) : 4u);
			caverna_art::write_actor_art(m_sprite_words, slot, type, 0u);
		}
		for (eng::u8 slot = 0u; slot < kSpriteCount; ++slot) {
			eng::graphics::Visual visual {};
			visual.pixels = eng::Span<const eng::u16> {
				m_sprite_words.data() + static_cast<eng::usize>(slot) * 32u, 32u};
			visual.w = 16u;
			visual.h = 16u;
			visual.bitplanes = 2u;
			m_visuals[slot] = m_world->add_visual(visual);
		}
		caverna_art::write_actor_art(m_sprite_words, kAnimFirstSlot, 1u, 0u);
		caverna_art::write_actor_art(m_sprite_words, static_cast<eng::u8>(kAnimFirstSlot + 1u), 1u, 1u);
		m_bullet_visual = m_visuals[kBulletSpriteSlot];
		{
			eng::graphics::Visual anim {};
			anim.pixels = eng::Span<const eng::u16> {
				m_sprite_words.data() + static_cast<eng::usize>(kAnimFirstSlot) * 32u, 64u};
			anim.w = 16u;
			anim.h = 16u;
			anim.bitplanes = 2u;
			anim.frame_count = 2u;
			anim.frame_stride = 64u;
			m_anim_visual = m_world->add_visual(anim);
			if (!m_anim_visual.valid()) eng::amiga::mark_failed(eng::debug::BootFail::Game);
		}
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			if (!spawn_enemy(i)) {
				eng::amiga::mark_failed(eng::debug::BootFail::Game);
				return;
			}
		}
		eng::scene::SpriteDesc desc {};
		desc.content = eng::scene::SpriteVisualRef::simple(m_visuals[0]);
		desc.hint.policy = eng::scene::SpritePolicy::Sprite;
		desc.hint.channel = 0u;
		desc.x = player_screen_x();
		desc.y = player_screen_y();
		m_actor_ids[0] = m_world->add_actor(desc);
		if (!m_actor_ids[0].valid()) eng::amiga::mark_failed(eng::debug::BootFail::Game);
	}

	/// Da de alta (o reutiliza el canal de) un enemigo. El respawn vuelve a
	/// entrar por `add_actor`, así que el stress prueba altas/bajas reales.
	[[nodiscard]] bool spawn_enemy(eng::u8 i) {
		if (i >= kEnemyCount) return false;
		if (m_actor_ids[static_cast<eng::u8>(i + 1u)].valid()) return true;
		eng::scene::SpriteDesc desc {};
		const bool animated = i == 0u;
		desc.content = eng::scene::SpriteVisualRef::simple(
			animated ? m_anim_visual : m_visuals[static_cast<eng::u8>(i + 1u)]);
		desc.hint.policy = eng::scene::SpritePolicy::Sprite;
		if (animated) desc.animation = &m_enemy_animation;
		if (i + 1u < 8u) desc.hint.channel = static_cast<eng::u8>(i + 1u);
		desc.x = enemy_screen_x(i);
		desc.y = enemy_screen_y(i);
		m_actor_ids[static_cast<eng::u8>(i + 1u)] = m_world->add_actor(desc);
		if (!m_actor_ids[static_cast<eng::u8>(i + 1u)].valid()) return false;
		enemy_alive[i] = true;
		enemy_respawn[i] = 0u;
		return true;
	}

	/// Cámara con **zonas muertas** en ambos ejes: mantiene al jugador dentro de una
	/// ventana segura y solo desplaza el mundo al salir de ella. El temblor del ratón o el
	/// relieve ya no hacen oscilar la cámara cada frame: invertir el scroll del ring
	/// XLimited cada frame costaba varios blits extra y tiraba los fps (~40 fps medidos;
	/// con la zona muerta, ~49,5).
	void follow_camera() {
		constexpr eng::s32 kAnchorX = 152;
		constexpr eng::s32 kDeadzoneX = 32;
		constexpr eng::s32 kDeadzoneTop = 48;
		constexpr eng::s32 kDeadzoneBottom = 48;
		const eng::s32 max_x = static_cast<eng::s32>(kMapWidth * kTile) - kWidth;
		const eng::s32 max_y = static_cast<eng::s32>(kMapHeight * kTile) - kHeight;
		const eng::s32 current_x = m_world->camera_x();
		const eng::s32 current_y = m_world->camera_y();
		const eng::s32 screen_x = static_cast<eng::s32>(m_player.x) - current_x;
		const eng::s32 left = kAnchorX - kDeadzoneX;
		const eng::s32 right = kAnchorX + kDeadzoneX;
		eng::s32 target_x = current_x;
		if (screen_x < left) {
			target_x = static_cast<eng::s32>(m_player.x) - left;
		} else if (screen_x > right) {
			target_x = static_cast<eng::s32>(m_player.x) - right;
		}
		if (target_x < 0) target_x = 0;
		if (target_x > max_x) target_x = max_x;

		eng::s32 target_y = current_y;
		const eng::s32 screen_y = static_cast<eng::s32>(m_player.y) - current_y;
		const eng::s32 bottom = static_cast<eng::s32>(kHeight - kPlayerSize - kDeadzoneBottom);
		if (screen_y < kDeadzoneTop) {
			target_y = static_cast<eng::s32>(m_player.y) - kDeadzoneTop;
		} else if (screen_y > bottom) {
			target_y = static_cast<eng::s32>(m_player.y) - bottom;
		}
		if (target_y < 0) target_y = 0;
		if (target_y > max_y) target_y = max_y;
		m_world->set_camera(target_x, target_y);
	}

	void place_player() {
		const eng::s16 sx = player_screen_x();
		const eng::s16 sy = player_screen_y();
		if (sx == m_player_sx && sy == m_player_sy) return;
		if (!m_world->move_actor(m_actor_ids[0], sx, sy)) return;
		m_player_sx = sx;
		m_player_sy = sy;
	}

	/// Cambia la pose de arte cada 8 frames. La posición se actualiza aparte en
	/// cada frame; este gate solo afecta al dibujo (alas/patas), no al sprite.
	void animate_enemies(eng::u32 frame) {
		const auto anim_state = eng::actor_animation_state(budget_tight, frame, animation_budget);
		if (!anim_state.update) return;
		const eng::u8 phase = static_cast<eng::u8>((frame >> 3u) & 1u);
		eng::u16 updated = 0u;
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			// El enemigo 0 usa `graphics::Animation`; el tick lo lleva el director con
			// `advance_animations`, no una reescritura manual de DATA.
			if (i == 0u || !enemy_alive[i]) continue;
			if (updated >= anim_state.sprite_data_budget) break;
			caverna_art::write_actor_art(m_sprite_words, static_cast<eng::u8>(i + 1u),
						     static_cast<eng::u8>((i % 3u) + 1u), phase);
			++updated;
		}
	}

	/// Patrulla y hace flotar a los enemigos en cada frame (sin gate de
	/// posición). La cámara ya está actualizada antes de refrescar los sprites.
	void update_enemies(eng::u32 frame) {
		constexpr eng::s8 kBob[8] {0, 1, 2, 1, 0, -1, -2, -1};
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			if (!enemy_alive[i]) {
				if (enemy_respawn[i] > 0u) --enemy_respawn[i];
				if (enemy_respawn[i] == 0u && spawn_enemy(i)) { ++m_respawns; ++m_reuses; }
				continue;
			}
			enemy_x[i] = static_cast<eng::s16>(enemy_x[i] + enemy_dx[i]);
			if (enemy_x[i] < 16) {
				enemy_x[i] = 16;
				enemy_dx[i] = static_cast<eng::s8>(-enemy_dx[i]);
			}
			if (enemy_x[i] > static_cast<eng::s16>(kMapWidth * kTile - 16u)) {
				enemy_x[i] = static_cast<eng::s16>(kMapWidth * kTile - 16u);
				enemy_dx[i] = static_cast<eng::s8>(-enemy_dx[i]);
			}
			const auto degrade = eng::budget_degrade(budget_tight, budget_policy);
			const eng::u8 bob = !degrade.bob
				? 0u : static_cast<eng::u8>((frame + static_cast<eng::u32>(i) * 3u) & 7u);
			enemy_y[i] = static_cast<eng::s16>(enemy_base_y[i] + kBob[bob]);
			(void)m_world->move_actor(m_actor_ids[static_cast<eng::u8>(i + 1u)],
						 enemy_screen_x(i), enemy_screen_y(i));
		}
	}

	/// Resuelve el contacto jugador/enemigo con una reacción mínima: invierte la
	/// patrulla y deja al jugador en la posición horizontal previa.
	void resolve_enemy_hits(eng::s16 old_wx) {
		const eng::Box player { m_player.x, m_player.y, kPlayerSize, kPlayerSize };
		for (eng::u8 i = 0u; i < kEnemyCount; ++i) {
			if (!enemy_alive[i]) continue;
			const eng::Box enemy { enemy_x[i], enemy_y[i], kPlayerSize, kPlayerSize };
			if (eng::overlaps(player, enemy)) {
				enemy_dx[i] = static_cast<eng::s8>(-enemy_dx[i]);
				m_player.x = old_wx;
			}
		}
	}

	/// Dispara un proyectil: alta **dinámica** en el director durante `update`. La pasada
	/// de sprites pide una emisión completa para que el canal nuevo se publique en la
	/// copperlist (no basta el refresh de posiciones).
	void spawn_bullet() {
		Bullet& b = m_bullets[m_next_bullet];
		if (++m_next_bullet >= kMaxBullets) m_next_bullet = 0u;
		if (b.id.valid()) {
			(void)m_world->remove_actor(b.id);
			b.id = {};
			++m_reuses;
		}
		if (!m_bullet_visual.valid()) return;
		eng::scene::SpriteDesc desc {};
		desc.content = eng::scene::SpriteVisualRef::simple(m_bullet_visual);
		desc.hint.policy = eng::scene::SpritePolicy::Sprite;
		desc.x = static_cast<eng::s16>(player_screen_x() + 8);
		desc.y = static_cast<eng::s16>(player_screen_y() + 4);
		b.id = m_world->add_actor(desc);
		b.wx = static_cast<eng::s16>(m_player.x + 8);
		b.y = static_cast<eng::s16>(m_player.y + 4);
		b.life = kBulletLife;
	}

	/// Avanza los proyectiles en mundo, recicla los que salen o caducan y refresca su
	/// posición de pantalla con la cámara de este frame. Devuelve `true` si alguno
	/// impactó en un enemigo (el llamador emite el SFX `hit` una vez por frame).
	bool update_bullets() {
		bool touched_enemy = false;
		for (eng::u8 i = 0u; i < kMaxBullets; ++i) {
			Bullet& b = m_bullets[i];
			if (!b.id.valid()) continue;
			b.wx = static_cast<eng::s16>(b.wx + kBulletSpeed);
			if (b.life > 0u) --b.life;
			const bool out = b.life == 0u ||
				b.wx > static_cast<eng::s16>(kMapWidth * kTile - 8u);
			bool hit = false;
			const eng::Box bullet { b.wx, b.y, 8u, 8u };
			for (eng::u8 e = 0u; e < kEnemyCount; ++e) {
				if (!enemy_alive[e]) continue;
				if (!eng::overlaps(bullet, eng::Box { enemy_x[e], enemy_y[e],
							      kPlayerSize, kPlayerSize })) continue;
				(void)m_world->remove_actor(m_actor_ids[static_cast<eng::u8>(e + 1u)]);
				m_actor_ids[static_cast<eng::u8>(e + 1u)] = {};
				enemy_alive[e] = false;
				enemy_respawn[e] = kEnemyRespawnFrames;
				++m_hits;
				touched_enemy = true;
				if (eng::budget_degrade(budget_tight, budget_policy).particles) spawn_spark(enemy_x[e], enemy_y[e]);
				hit = true;
				break;
			}
			if (hit || out) {
				(void)m_world->remove_actor(b.id);
				b.id = {};
				continue;
			}
			(void)m_world->move_actor(b.id, static_cast<eng::s16>(b.wx - m_world->camera_x()),
						 static_cast<eng::s16>(b.y - m_world->camera_y()));
		}
		return touched_enemy;
	}

	/// Chispa decorativa de impacto; usa el arte del proyectil y se retira sola.
	void spawn_spark(eng::s16 wx, eng::s16 y) {
		Spark& s = m_sparks[m_next_spark];
		if (++m_next_spark >= kMaxSparks) m_next_spark = 0u;
		if (s.id.valid()) {
			(void)m_world->remove_actor(s.id);
			s.id = {};
		}
		if (!m_bullet_visual.valid()) return;
		eng::scene::SpriteDesc desc {};
		desc.content = eng::scene::SpriteVisualRef::simple(m_bullet_visual);
		desc.hint.policy = eng::scene::SpritePolicy::Sprite;
		desc.x = static_cast<eng::s16>(wx - m_world->camera_x());
		desc.y = static_cast<eng::s16>(y - m_world->camera_y());
		s.id = m_world->add_actor(desc);
		s.wx = wx;
		s.y = y;
		s.vx = static_cast<eng::s8>((wx & 1) ? -2 : 2);
		s.vy = -2;
		s.life = 12u;
	}

	void clear_sparks() {
		for (eng::u8 i = 0u; i < kMaxSparks; ++i) {
			if (!m_sparks[i].id.valid()) continue;
			(void)m_world->remove_actor(m_sparks[i].id);
			m_sparks[i].id = {};
		}
	}

	void update_sparks() {
		if (!eng::budget_degrade(budget_tight, budget_policy).particles) {
			clear_sparks();
			return;
		}
		for (eng::u8 i = 0u; i < kMaxSparks; ++i) {
			Spark& s = m_sparks[i];
			if (!s.id.valid()) continue;
			s.wx = static_cast<eng::s16>(s.wx + s.vx);
			s.y = static_cast<eng::s16>(s.y + s.vy);
			s.vy = static_cast<eng::s8>(s.vy + 1);
			if (s.life > 0u) --s.life;
			if (s.life == 0u || s.wx < 0 || s.y < 0 ||
			    s.wx > static_cast<eng::s16>(kMapWidth * kTile - 1u) ||
			    s.y > static_cast<eng::s16>(kMapHeight * kTile - 1u)) {
				(void)m_world->remove_actor(s.id);
				s.id = {};
				continue;
			}
			(void)m_world->move_actor(s.id, static_cast<eng::s16>(s.wx - m_world->camera_x()),
						 static_cast<eng::s16>(s.y - m_world->camera_y()));
		}
	}

	/// Inicializa el arte, la escena y los actores, y registra la capa en el `App`.
	void init(auto& app) {
		eng::os::input_enable(eng::os::InputMouse | eng::os::InputJoystick);
		caverna_art::build();
		// Registro único del manifiesto (kind:"tilemap"): el asset es la fuente de
		// banco, ids y paleta; el juego no pasa punteros sueltos.
		auto& assets = app.game_assets();
		if (!caverna_assets::register_assets(assets)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		const auto palette_words = assets.palette("pal");
		if (palette_words.empty()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		const auto bg_asset = app.template load<eng::playfield::TilemapView>("cave");
		const auto fg_asset = app.template load<eng::playfield::TilemapView>("terrain");
		if (!bg_asset.valid() || !fg_asset.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		// El banco planar del asset es la única fuente de tiles: se convierte al
		// BlocksBitmap interleaved que consume XLimited. Los callbacks quedan solo
		// como fallback de escenas que no usan `Assets`.
		m_xlim_bg = playfield::xlimited_build_blocks_bitmap_from_planar(
			app.memory_manager(), kPlanes, kTile, kTile, caverna_art::kTilesetCount,
			bg_asset.bank, bg_asset.bank_stride_words);
		m_xlim_fg = playfield::xlimited_build_blocks_bitmap_from_planar(
			app.memory_manager(), kPlanes, kTile, kTile, caverna_art::kTilesetCount,
			fg_asset.bank, fg_asset.bank_stride_words);
		if (!m_xlim_bg.valid() || !m_xlim_fg.valid()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}

		// Plan de escena: un campo de scroll (BG) + un lienzo FG (rol `Foreground`,
		// `content = Canvas`). `apply_dpf_plan` siembra geometría, paleta y roles.
		playfield::ScrollPlan bg {};
		bg.viewport_w = kWidth;
		bg.viewport_h = kHeight;
		bg.tile_w = kTile;
		bg.tile_h = kTile;
		bg.planes = kPlanes;
		bg.display_height = kRingHeight;
		bg.tilemap.palette = eng::PaletteWords {palette_words.data(), palette_words.size()};
		playfield::ScrollPlan fg = bg;
		eng::scene::ScenePlan<2u> plan {};
		(void)plan.add(eng::scene::LayerRole::Background, eng::scene::LayerPlacement {}, bg);
		(void)plan.add(eng::scene::LayerRole::Foreground,
			       eng::scene::LayerPlacement {0u, 0u, 2u}, fg);
		// El plan siembra geometría/paleta/roles al arrancar; los mapas y callbacks son del juego.
		// El mundo lo **posee el App** (§7.1): el juego solo guarda un Ref; `own_world`
		// lo construye en el almacén del App (sin heap) y lo destruye al terminar.
		m_world = app.template own_world<World>();
		// Scroll hardware 8-way: X e Y por el motor XLimited, con la cámara siguiendo al jugador.
		m_world->config().y_mode = playfield::AxisPolicy::Ring;
		m_world->config().direction = playfield::DirectionPolicy::Bidirectional;
		m_world->config().max_step = 2u;
		// map = PF1 (cueva de fondo); map2 = PF2 (terreno delante).
		m_world->config().map.cells = eng::Span<const eng::u16> {bg_asset.tiles, static_cast<eng::usize>(bg_asset.cols) * bg_asset.rows};
		m_world->config().map.height = kMapHeight;
		m_world->config().map.wrap_x = 0u;
		m_world->config().map.wrap_y = 0u;
		m_world->config().map.empty_tile = 15u;
		m_world->config().map2.cells = eng::Span<const eng::u16> {fg_asset.tiles, static_cast<eng::usize>(fg_asset.cols) * fg_asset.rows};
		m_world->config().map2.height = kMapHeight;
		m_world->config().map2.wrap_x = 0u;
		m_world->config().map2.wrap_y = 0u;
		m_world->config().map2.empty_tile = 0u; // el tile 0 de PF2 es transparente
		m_world->config().tileset_count = kTilesetCount;
		m_world->config().fg_row_fn = &caverna_art::cave_row;    // PF1: muro de cueva
		m_world->config().bg_row_fn = &caverna_art::terrain_row; // PF2: terreno
		m_world->config().blocks_prebuilt = m_xlim_bg.data();
		m_world->config().blocks_prebuilt_size = static_cast<eng::u32>(m_xlim_bg.size());
		m_world->config().blocks_prebuilt2 = m_xlim_fg.data();
		m_world->config().blocks_prebuilt2_size = static_cast<eng::u32>(m_xlim_fg.size());
		m_world->config().sprite_data_bytes = kSpriteCount * kSpriteBytes;
		m_world->config().max_step = 2u;
		if (!m_world->begin(app, plan)) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_world->set_animation_budget(animation_budget);
		init_sprites();
		// **Audio de juego por nombre** (activo por defecto; `-DCAVERNA_NO_AUDIO=1` lo
		// desactiva): `audio_init` arranca el mixer tras el takeover; `define_sfx` registra la
		// politica de cada SFX (muestra + cooldown/instancias/ducking) desde el manifiesto y
		// `play_music` arranca el tema (el `App` lo avanza en VBlank y aplica la politica en
		// `update`). El juego no ve canales, `SfxDef` ni el mixer. `src/audio-gate.sh` valida
		// musica + SFX aceptados con detalle 0xca000002; el coste del mixer en WinUAE no es
		// apreciable frente al build sin audio (ver AUDIO_MIXER.md §Rendimiento).
#if !defined(CAVERNA_NO_AUDIO)
		if (!app.audio_init()) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		if (!app.define_sfx("jump", {.priority = 2u, .max_instances = 2u,
					    .cooldown_frames = 4u, .duck_music = false}) ||
		    !app.define_sfx("shot", {.priority = 3u, .max_instances = 3u,
					    .cooldown_frames = 2u, .duck_music = false}) ||
		    !app.define_sfx("hit", {.priority = 4u, .max_instances = 2u,
					   .cooldown_frames = 6u, .duck_music = true})) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		if (!app.play_music("theme")) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
#endif
#if defined(CAVERNA_ANIMATION_GATE)
		enemy_x[0] = 32;
		enemy_y[0] = 88;
		(void)m_world->move_actor(m_actor_ids[1], 32, 88);
#endif
		ready = true;
		if (!kCollisionGate && !kAudioGate) eng::amiga::mark_ready();
	}

	/// SFX por nombre a traves de la fachada: contabiliza que el engine acepto el disparo
	/// (canal valido tras aplicar la politica del `GameAudio`). El juego no ve canales.
	/// Con `-DCAVERNA_NO_AUDIO=1` es un no-op (no se arranca el mixer).
	template <class App>
	void sfx(App& app, const char* name) {
#if !defined(CAVERNA_NO_AUDIO)
		if (app.play_sfx(name) >= 0) ++m_sfx_ok;
#else
		(void)app;
		(void)name;
#endif
	}

	/// Comprobacion del gate de audio (J2): musica sonando + mixer avanzando + SFX aceptados.
	void check_audio_gate(auto& app) {
#if !defined(CAVERNA_NO_AUDIO)
		if (!kAudioGate || gate_done || app.frame() < 120u) return;
		gate_done = true;
		const bool ok = app.audio().music_playing() && app.audio().sfx().counter() > 0u &&
				m_sfx_ok >= kAudioGateMinSfx;
		if (ok) {
			eng::amiga::mark_ready(kAudioGateReadyDetail);
		} else {
			// Detalle de fallo con los SFX aceptados en el byte alto (diagnostico del gate).
			constexpr eng::u32 kSfxCountMask = 0xffu;
			const eng::u32 sfx_bits =
				static_cast<eng::u32>(m_sfx_ok & kSfxCountMask) << 8u;
			eng::debug::mark_failed(eng::debug::g_eng_run_status,
						kAudioGateFailDetail | sfx_bits);
		}
#else
		(void)app;
#endif
	}

	/// Lee entrada por mensajes, integra gravedad/salto y resuelve la colisión
	/// contra el tilemap antes de mover la cámara y refrescar los sprites.
	void update(auto& app) {
		if (!ready) return;
#if defined(CAVERNA_CIA_PROBE)
		// Sonda CIA-B: inicio del trabajo de este frame (`update`+`render`), excluyendo la
		// espera al VBlank. Medida en ticks E (709 kHz PAL, ~1,4 µs) con `eng::os::ticks_now()`.
		{
			const eng::u32 now = eng::os::ticks_now();
			if (app.frame() >= kCiaProbeSkipFrames && m_cia_have_prev) {
				m_cia_period_sum += now - m_cia_prev_start;
				++m_cia_period_n;
			}
			m_cia_prev_start = now;
			m_cia_have_prev = true;
			m_cia_frame_start = now;
		}
#endif
#if defined(CAVERNA_ANIMATION_GATE)
		// Gate de arte: la escena y los actores quedan quietos; solo avanza el
		// actor que usa `graphics::Animation`, para que el diff de frames mida
		// exclusivamente sus frames animados.
		m_world->advance_animations(1u);
		return;
#endif
		eng::s16 mouse_dx = 0;
		auto& port = eng::os::system_port();
		if (!port.empty()) {
			eng::os::Msg msg {};
			while (port.pop(msg)) {
				switch (msg.type) {
				case eng::os::MsgType::MouseMove:
					mouse_dx = static_cast<eng::s16>(mouse_dx + msg.payload.mouse.dx);
					break;
				case eng::os::MsgType::MouseButton:
					mouse_buttons = msg.payload.mouse.buttons;
					break;
				case eng::os::MsgType::Joystick:
					if (msg.payload.joy.port == 2u) {
						joy_left = (msg.payload.joy.dirs & eng::amiga::kJoyLeft) != 0u;
						joy_right = (msg.payload.joy.dirs & eng::amiga::kJoyRight) != 0u;
						joy_up = (msg.payload.joy.dirs & eng::amiga::kJoyUp) != 0u;
						joy_down = (msg.payload.joy.dirs & eng::amiga::kJoyDown) != 0u;
						joy_fire = msg.payload.joy.fire;
					}
					break;
				default:
					break;
				}
			}
		}
		// 2 px/frame: el parcheo por placement (incluidos los rearmes de un canal
		// multiplexado) mantiene el frame dentro del campo; medido 49,87 fps con
		// entrada real sostenida.
		const eng::s16 dx =
			static_cast<eng::s16>((joy_right ? 2 : 0) - (joy_left ? 2 : 0) + mouse_dx);
		const bool jump_down = (joy_fire != 0u) || ((mouse_buttons & 1u) != 0u) || joy_up;
		const bool fire_down = (joy_fire != 0u) || ((mouse_buttons & 1u) != 0u);
		const bool jump_pressed = jump_down && !jump_prev;

		if (fire_down && !fire_prev) {
			spawn_bullet();
			sfx(app, "shot");
		}
		if (kStressAutoFire && (app.frame() & 7u) == 0u) {
			spawn_bullet();
			sfx(app, "shot");
		}
		jump_prev = jump_down;
		fire_prev = fire_down;

		const eng::s16 old_wx = m_player.x;
		const bool grounded = eng::scene::has_contact(m_player.contacts,
							  eng::scene::contact_down);
		if (jump_pressed) m_actions.press(kActionJump, static_cast<eng::u8>(kJumpBufferFrames));
		if (grounded) m_coyote.start(kCoyoteFrames); else m_coyote.tick();
		bool jumped = false;
		if (m_actions.available(kActionJump) && (grounded || m_coyote.active())) {
			if (m_actions.consume(kActionJump)) {
				m_player.vy = kJump;
				m_coyote.clear();
				m_player.contacts &= static_cast<eng::u8>(~eng::scene::contact_down);
				jumped = true;
				sfx(app, "jump");
			}
		}
		m_player.vx = dx;
		if (m_player.vx > kMaxWalk) m_player.vx = kMaxWalk;
		if (m_player.vx < -kMaxWalk) m_player.vx = -kMaxWalk;
		m_player.vy += kGravity;
		if (m_player.vy > 8) m_player.vy = 8;
		(void)eng::scene::move_kinematic(m_player, kTileQuery);
		(void)eng::scene::probe_contact(m_player, eng::scene::contact_down, kTileQuery);
		if (!jumped && m_actions.available(kActionJump) &&
		    eng::scene::has_contact(m_player.contacts, eng::scene::contact_down)) {
			(void)m_actions.consume(kActionJump);
			m_player.vy = kJump;
			m_player.contacts &= static_cast<eng::u8>(~eng::scene::contact_down);
			sfx(app, "jump");
		}
		m_actions.tick();

		resolve_enemy_hits(old_wx);
		follow_camera();
		if (update_bullets()) sfx(app, "hit");
		place_player();
		update_enemies(app.frame());
		update_sparks();
		check_audio_gate(app);
		if (eng::budget_degrade(budget_tight, budget_policy).animate) {
			animate_enemies(app.frame());
			const auto anim_state = eng::actor_animation_state(
				budget_tight, app.frame(), animation_budget);
			if (anim_state.update) m_world->advance_animations(anim_state.ticks);
		}
		if (kCollisionGate && !gate_done && (app.frame() & 1u) == 0u && app.frame() >= 120u) {
			gate_done = true;
			if (m_hits >= kGateMinHits && m_respawns >= kGateMinRespawns &&
			    m_reuses >= kGateMinReuses) {
				eng::amiga::mark_ready(kGateReadyDetail);
			} else {
				const eng::u32 gate_detail = kGateFailDetail |
					(static_cast<eng::u32>(m_hits & 0xffu) << 16u) |
					(static_cast<eng::u32>(m_respawns & 0xffu) << 8u) |
					static_cast<eng::u32>(m_reuses & 0xffu);
				eng::debug::mark_failed(eng::debug::g_eng_run_status, gate_detail);
			}
		}
		// La capa de sprites (conducida por el `App`) compone/refresca después de este
		// update y antes del scroll; el juego no publica placements ni copperlist.
#if defined(CAVERNA_CIA_PROBE)
		m_cia_update_ticks = eng::os::ticks_now() - m_cia_frame_start;
#endif
	}

	/// El `App` materializa el mundo y conduce el motor; el juego solo publica telemetría.
	/// El overlay de host (`HostHud`) se **sortea** cada `kHudDrawFrames`: `draw` cruza a
	/// UaeLib del host y puede costar un VBlank (`host_hud.hpp`), mientras `tick` (cada
	/// frame) mantiene la ventana de fps. Con audio de juego activo, redibujar cada 8
	/// frames perdía ~15 k ciclos/frame (DT-052); el presupuesto se muestrea cada 8.
	void render(auto& app) {
#if defined(CAVERNA_CIA_PROBE)
		m_cia_render_start = eng::os::ticks_now();
#endif
#if !defined(CAVERNA_ANIMATION_GATE)
		const bool sample_budget = (app.frame() & kBudgetSampleMask) == 0u;
		if (sample_budget) budget_tight = !app.frame_budget().within_budget();
		m_host_hud.tick(app.frame(), eng::debug::prof_clock());
		if (sample_budget && (app.frame() & (kHudDrawFrames - 1u)) == 0u) {
#if defined(CAVERNA_CIA_PROBE)
			const eng::u32 cia_hud_t0 = eng::os::ticks_now();
#endif
			eng::util::TextLine<128> stats;
#if defined(CAVERNA_CIA_PROBE)
			// Ticks CIA-B: periodo entre updates, trabajo por frame (update+render) y bloque HUD.
			stats << "CP" << (m_cia_period_n != 0u ? m_cia_period_sum / m_cia_period_n : 0u)
			      << " CW" << (m_cia_work_n != 0u ? m_cia_work_sum / m_cia_work_n : 0u)
			      << "/" << m_cia_work_max << " HH" << m_cia_hud_max;
#else
			const auto budget = app.frame_budget();
			stats << "J" << budget.blit.jobs << "/" << budget.blit.words
			      << " H" << m_hits << " R" << m_respawns << " U" << m_reuses
			      << " HW" << budget.sprites.hw << " BOB" << budget.sprites.bob
			      << " D" << budget.sprites.data_deferred
			      << " A" << budget.audio_voices << "/" << budget.audio_channels
			      << " B" << eng::util::scaled(budget.bus.remaining_pct10, 1u) << "%";
			if (budget_tight) stats << " !";
#endif
			m_host_hud.draw(app.debug(), "CAVERNA DEMO 500", eng::debug::Version {1u, 0u},
					app.frame(), eng::debug::prof_clock(), stats.c_str());
#if defined(CAVERNA_CIA_PROBE)
			const eng::u32 cia_hud_dt = eng::os::ticks_now() - cia_hud_t0;
			if (cia_hud_dt > m_cia_hud_max) m_cia_hud_max = cia_hud_dt;
#endif
		}
#endif
#if defined(CAVERNA_CIA_PROBE)
		// Trabajo del frame = update (medido antes del wait) + render (este tramo), sin la
		// espera al VBlank intermedia (`update -> wait_vblank -> render`).
		if (app.frame() >= kCiaProbeSkipFrames) {
			const eng::u32 work_ticks =
				m_cia_update_ticks + (eng::os::ticks_now() - m_cia_render_start);
			m_cia_work_sum += work_ticks;
			++m_cia_work_n;
			if (work_ticks > m_cia_work_max) m_cia_work_max = work_ticks;
		}
#endif
	}

	eng::debug::HostHud m_host_hud {};
#if defined(CAVERNA_CIA_PROBE)
	/// Ticks E de CIA-B al empezar el `update` del frame (sonda `CAVERNA_CIA_PROBE`).
	eng::u32 m_cia_frame_start = 0u;
	eng::u32 m_cia_update_ticks = 0u;
	eng::u32 m_cia_render_start = 0u;
	eng::u32 m_cia_work_sum = 0u;
	eng::u32 m_cia_work_max = 0u;
	eng::u32 m_cia_work_n = 0u;
	eng::u32 m_cia_hud_max = 0u;
	eng::u32 m_cia_prev_start = 0u;
	eng::u32 m_cia_period_sum = 0u;
	eng::u32 m_cia_period_n = 0u;
	bool m_cia_have_prev = false;
	static constexpr eng::u32 kCiaProbeSkipFrames = 200u;
#endif
};

/// Instancia única del juego en BSS: escena, director y buffers son grandes; en la pila de
/// `main` podían corromper los locales de `init` (el plan se leía como `Bands`).
CavernaGame g_game {};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 1u;
	return eng::amiga::run_demo(g_game, display, eng::amiga::VblankWait::Polling);
}
