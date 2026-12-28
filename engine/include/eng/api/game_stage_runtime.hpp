#pragma once

/// \file game_stage_runtime.hpp
/// **Arranque y host del contrato D de escenario** (`eng::run_stage_game`): conduce un juego D
/// que declara `StageSurface`/`BackgroundLayer` sobre los motores de escenario del engine sin
/// mezclar `Screen` planar. En Amiga el host (`ScrollStageHost`) envuelve `BitmapStage`/`FlatScrollLayer`
/// (F1) y usa su memoria, takeover, Copper y doble buffer; en host/contrato ejecuta un host
/// simulado con framebuffer CPU para validar firmas, capas, scroll y vida de escena sin emulador.
///
/// La firma de `run_stage_game` y el tipo `StageSurface` están documentados en
/// `docs/engine/architecture/display-hosts.md` (contrato F0) y `GAME_API_V1_SPEC.md`.
///
/// ```cpp
/// struct Demo {
///     eng::BackgroundLayer bg {};
///     void init(auto& app) {
///         bg.bitmap = app.assets().bitmap("fondo");
///         bg.view_w = 320u; bg.view_h = 208u; bg.planes = ...; // ver BackgroundLayer
///         (void)app.add_background_layer(bg);
///     }
///     void update(auto& app) { bg.scroll_x += 2; (void)app.surface(); }
/// };
/// int main() { eng::GameDisplay d {}; Demo g {}; return eng::run_stage_game(g, d); }
/// ```

#include <eng/api/display.hpp>
#include <eng/api/game.hpp>
#include <eng/api/game_api_runtime.hpp>
#include <eng/api/game_api_types.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/version.hpp>
#include <eng/graphics/bitmap.hpp>
#include <eng/graphics/bitmap_view.hpp>

#if defined(ENG_AMIGA)
#include <eng/field/tile_map.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/platform/amiga/input_poll.hpp>
#include <eng/scene/plan.hpp>
#include <eng/scene/tilemap_world.hpp>
#include <eng/field/xlimited_scene.hpp>
#endif

namespace eng::detail {

#if defined(ENG_AMIGA)
/// Mapa fijo de hasta 256 columnas para el DPF D de escenario (corte 320x208, 16x16, DPF 3+3).
using StageTilemapMap = eng::playfield::FixedTileLayerMap<256u>;
/// Geometria fija del mundo DPF D de escenario: tile 16x16, anillo Y de 240 px, 3 planos por campo.
constexpr eng::playfield::ScrollConsts kStageTilemapScroll {16u, 16u, 240u, 240u * 3u, 3u};
/// Motor DPF 3+3 del host para declaraciones `StageTilemap` (capacidades minimas sin actores).
using StageTilemapWorld = eng::scene::TilemapWorld<eng::amiga::AmigaBackend, StageTilemapMap,
						    kStageTilemapScroll, 24u, 20u, 1u, 1u, 48u, 4u>;
/// Capacidad fija de actores sprite D de escenario (slots 0..15).
constexpr eng::u8 kMaxStageSprites = 16u;
/// Slot de actor sprite D: hoja (16x16x2 interleaved), posicion de pantalla y handles del DP.
struct StageSpriteSlot {
	bool active = false;             ///< actor ya materializado en el mundo.
	bool pending = false;            ///< alta pedida en `init`, pendiente de materializar.
	eng::Bitmap sheet {};            ///< asset 16x16x2 interleaved (vista Chip viva).
	eng::s16 x = 0;                  ///< X actual de pantalla.
	eng::s16 y = 0;                  ///< Y actual de pantalla.
	eng::scene::SpriteId actor {};   ///< handle del director de sprites.
	eng::scene::VisualId visual {};  ///< handle del visual registrado.
};
#endif

/// **Aplicación que recibe un juego de escenario** (`StageApp`): envuelve el `App` real (o el de
/// contrato) y expone solo el vocabulario de escenario del contrato D: `surface()`,
/// `add_background_layer()`, `input()`, `assets()`, `save()`, `request_stop()`,
/// `stop_requested()`, audio por nombre, `effect_caps()` y `frame()`. No expone `screen()` ni `present()`: el sustrato planar no se mezcla con el
/// stage. El juego puede declarar `prestart(auto& app)` para leer `app.save()` con AmigaDOS vivo.
/// \tparam AppT tipo concreto del `App` que conduce el host (se deduce).
/// \tparam Owner host de escenario (`ScrollStageHost`) dueño de la superficie y las capas.
template <class AppT, class Owner>
class StageApp {
public:
	/// Construye la vista sobre el `App` y su host de escenario (ambos viven más que esta vista).
	/// \param app aplicación real del frame (se reenvían input/assets/audio/capas).
	/// \param owner host que resuelve `surface()` y registra capas.
	StageApp(AppT& app, Owner& owner) noexcept : m_app(app), m_owner(owner) {}

	/// Ventana visible y cámara actuales del escenario (`StageSurface`; validez según capas).
	/// \return `StageSurface` con geometría/planos/cámara; `valid() == false` si no hay capa.
	[[nodiscard]] StageSurface surface() const noexcept { return m_owner.surface(); }
	/// Registra una capa de fondo portable; el host decide la estrategia con `EffectCaps` y
	/// planos libres (`BackgroundPlan`) y la materializa en su motor de escenario.
	/// \param layer capa declarada por el juego (la conserva el juego; no se copia).
	/// \return `true` si quedó registrada; `false` si la tabla está llena, la capa no es válida
	/// o el backend no puede representarla (`BackgroundStrategy::None`).
	[[nodiscard]] bool add_background_layer(BackgroundLayer& layer) noexcept {
		return m_owner.add_background_layer(layer);
	}
	/// Declara el mundo DPF 3+3 de escenario (`StageTilemap`: dos `Tilemap` + paleta + camara).
	/// El host lo materializa con `TilemapWorld` (scroll hardware por Copper/anillo) y mueve la
	/// camara con `scroll_x`/`scroll_y`; no mezclar con `add_background_layer`/`Screen`.
	/// \param layer mundo tilemap D (vive en el juego; no se copia).
	/// \return `true` si la declaracion es valida y queda registrada.
	[[nodiscard]] bool set_tilemap(StageTilemap& layer) noexcept {
		return m_owner.set_tilemap(layer);
	}
	/// Da de alta (o reemplaza) un actor sprite HW del mundo de escenario en `slot` (0..15).
	/// La hoja es un `Bitmap` 16x16x2 interleaved (16 filas por frame, DAT/DATB; color 0
	/// transparente); `x`/`y` son coordenadas de pantalla (p. ej. mundo - `scroll_x/y`).
	/// \param slot indice fijo 0..15 del actor en el host.
	/// \param sheet bitmap de arte del actor (se conserva la vista del asset).
	/// \param x coordenada X de pantalla en pixeles.
	/// \param y coordenada Y de pantalla en pixel-linea.
	/// \return `true` si quedo registrado (se aplica al materializar el mundo DPF).
	[[nodiscard]] bool add_sprite(eng::u8 slot, const eng::Bitmap& sheet, eng::s16 x,
				      eng::s16 y) noexcept {
		return m_owner.add_sprite(slot, sheet, x, y);
	}
	/// Mueve el sprite `slot` a la posicion de pantalla `(x, y)`.
	/// \param slot indice 0..15.
	/// \param x nueva X de pantalla en pixeles.
	/// \param y nueva Y de pantalla en pixel-linea.
	/// \return `true` si el slot estaba registrado y se movio.
	bool move_sprite(eng::u8 slot, eng::s16 x, eng::s16 y) noexcept {
		return m_owner.move_sprite(slot, x, y);
	}
	/// Retira el sprite `slot` (el visual del actor queda reservado en el host).
	/// \param slot indice 0..15.
	/// \return `true` si estaba activo y se retiro.
	bool remove_sprite(eng::u8 slot) noexcept { return m_owner.remove_sprite(slot); }
	/// Estado de entrada del frame (joystick/pads, ratón, teclado) rellenado por los ganchos del
	/// host; el juego lo lee sin sondear registros.
	/// \return referencia al `Input` del `App`.
	[[nodiscard]] Input& input() noexcept { return m_app.input(); }
	/// Registro tipado de assets del manifiesto (`sprite`, `palette`, `music`, `bitmap`…).
	/// \return adaptador `GameAssets` del `App`.
	[[nodiscard]] GameAssets assets() noexcept { return m_app.assets(); }
	/// Almacén de guardado D (`SaveStore`) ligado al backend del `App`; en Amiga los slots se
	/// leen en `prestart` (DOS vivo) y se persisten en `flush_saves()` al volver al SO.
	/// \return referencia al `SaveStore` del `App`.
	[[nodiscard]] SaveStore& save() noexcept { return m_app.save(); }
	/// Capacidades de efectos que el host declara al juego para degradar calidad opcional; el
	/// núcleo ya resuelve cada intención con su política.
	/// \return `EffectCaps` del frontend activo (host de contrato: framebuffer simulado).
	[[nodiscard]] EffectCaps effect_caps() const noexcept { return m_owner.effect_caps(m_app); }
	/// Índice de frame del `App` (0 en el primero).
	/// \return número de frame actual.
	[[nodiscard]] u32 frame() const noexcept { return m_app.frame(); }
	/// Registra una política de SFX por nombre en el banco del backend.
	/// \param name nombre lógico estable (literal/tabla estática).
	/// \param spec política de disparo (cooldown/prioridad).
	/// \return `true` si quedó registrada.
	bool define_sfx(util::StringView name, SfxOptions options = {}) {
		return m_app.define_sfx(name, options);
	}
	/// Dispara un SFX por nombre con la política del banco (`define_sfx`).
	/// \param name nombre lógico del SFX.
	/// \param priority prioridad del disparo (mayor = más prioritaria).
	/// \return canal asignado (>= 0) o negativo si no sonó.
	s32 play_sfx(util::StringView name, s16 priority = 0) {
		return m_app.play_sfx(name, priority);
	}
	/// Arranca la música de un asset por nombre (detiene la anterior).
	/// \param name nombre lógico del asset de música.
	/// \return `true` si empezó.
	bool play_music(util::StringView name) { return m_app.play_music(name); }
	/// Detiene la música activa (no falla si no había).
	void stop_music() { m_app.stop_music(); }
	/// `true` si hay música sonando.
	[[nodiscard]] bool music_playing() { return m_app.music_playing(); }
	/// Pide terminar el bucle del `App` al acabar el frame actual (salida ordenada y flush de
	/// `SaveStore` en Amiga).
	void request_stop() noexcept { m_app.request_stop(); }
	/// `true` si `request_stop()` ya se pidió.
	[[nodiscard]] bool stop_requested() const noexcept { return m_app.stop_requested(); }
	/// Volumen maestro de juego (0..64, saturado).
	void set_master_volume(u8 volume) { m_app.set_master_volume(volume); }
	/// Volumen de música (0..64, saturado).
	void set_music_volume(u8 volume) { m_app.set_music_volume(volume); }
	/// Volumen de SFX (0..64, saturado).
	void set_sfx_volume(u8 volume) { m_app.set_sfx_volume(volume); }

private:
	AppT& m_app;    ///< aplicación real (no propietaria; vive el host).
	Owner& m_owner; ///< host de escenario que resuelve superficie y capas.
};

/// **Host D de escenario** (`ScrollStageHost`): conduce un juego de escenario a través del
/// ciclo `init/update/render` del `App`. En Amiga materializa la primera capa `BackgroundLayer`
/// sobre `BitmapStage`/`FlatScrollLayer` (config del mundo desde el bitmap de la capa, paleta
/// del `GameDisplay`, copia inicial del contenido, cámara desde `scroll_x`) y reutiliza
/// takeover, memoria, Copper y doble buffer del motor; en host/contrato simula un framebuffer
/// con copia CPU (estrategia `CpuBlit`) para probar capas y scroll sin emulador.
/// \tparam Game tipo del juego de escenario (`init`/`update`/`render` opcionales con `auto& app`).
template <class Game>
class ScrollStageHost {
public:
	/// Capacidad fija de capas registradas por el host (sin heap).
	static constexpr u8 kMaxLayers = 4u;

	/// Guarda la referencia al juego y la descripción del display (paleta/geometría base).
	/// \param game instancia del juego (la posee el `main`; debe sobrevivir al host).
	/// \param display display declarado por el juego (opcional; paleta por defecto si nulo).
	explicit ScrollStageHost(Game& game, Ref<const GameDisplay> display = {}) noexcept
		: m_game(game) {
		if (display.valid()) {
			const GameDisplay& d = *display;
			m_palette = PaletteWords {d.palette.color, GameDisplay::kPaletteEntries};
			const char* name = (d.name != nullptr && d.name[0] != '\0') ? d.name : "GAME";
			m_label << name;
			if (d.number != 0u) {
				m_label << ' ' << d.number;
			}
			m_version.major = d.version_major;
			m_version.minor = d.version_minor;
		} else {
			m_label << "GAME";
		}
	}

	/// Inicializa el host: audio de juego y ganchos de frame (Amiga), `init` del juego con el
	/// `StageApp` de escenario y materialización del motor (Amiga: `BitmapStage.begin` + copia
	/// del bitmap de la capa + takeover). En host/contrato solo conduce `init`.
	/// \param app fachada del `App` que conduce el host (se deduce).
	void init(auto& app) {
#if defined(ENG_AMIGA)
		m_app = static_cast<void*>(&app);
		m_caps = app.effect_caps();
		(void)app.audio_init(eng::audio::audio_config_for(eng::audio::AudioMode::Game));
		register_manifest_assets(app);
		install_hooks<decltype(app)>(app);
#endif
		StageApp<decltype(app), ScrollStageHost> stage_app {app, *this};
#if defined(ENG_AMIGA)
		m_caps = app.effect_caps();
#else
		m_caps = host_caps();
#endif
		if constexpr (requires { m_game.init(stage_app); }) {
			m_game.init(stage_app);
		}
#if defined(ENG_AMIGA)
		// F3: si el juego aporta un motor de escenario DPF/Xlimited (`stage_begin_dpf`), el host
		// lo conduce en vez de materializar la capa sobre `BitmapStage` (Single).
		if constexpr (requires { m_game.stage_begin_dpf(app); }) {
			if (!m_game.stage_begin_dpf(app)) {
				::eng::amiga::mark_failed(::eng::debug::BootFail::Display);
				return;
			}
			m_dpf = true;
			m_ready = true;
		} else if (m_tilemap.valid()) {
			// Ruta D pura de escenario DPF 3+3: el juego declaro dos Tilemap + paleta/camara.
			if (!materialize_tilemap(app)) {
				::eng::amiga::mark_failed(::eng::debug::BootFail::Display);
				return;
			}
		} else if (!materialize(app)) {
			::eng::amiga::mark_failed(::eng::debug::BootFail::Display);
			return;
		}
		::eng::amiga::mark_ready();
#endif
	}

	/// **Pre-arranque D (AmigaDOS vivo):** reenvía `game.prestart(stage_app)` si el juego lo
	/// declara, antes del takeover; es el sitio seguro para leer `app.save()` con DOS.
	/// \param app fachada del `App`.
	void prestart(auto& app) {
		StageApp<decltype(app), ScrollStageHost> stage_app {app, *this};
		if constexpr (requires { m_game.prestart(stage_app); }) {
			m_game.prestart(stage_app);
		}
	}

	/// Reenvía el `update` del juego y sincroniza la cámara del motor con la capa principal
	/// (`scroll_x` efectivo tras parallax) y la superficie expuesta al juego.
	/// \param app fachada del `App` del frame.
	void update(auto& app) {
		StageApp<decltype(app), ScrollStageHost> stage_app {app, *this};
		if constexpr (requires { m_game.update(stage_app); }) {
			m_game.update(stage_app);
		}
#if defined(ENG_AMIGA)
		if (m_ready && m_tilemap.valid() && m_tilemap_world.valid()) {
			m_tilemap_world->set_camera(m_tilemap->scroll_x, m_tilemap->scroll_y);
		} else if (m_ready && !m_dpf) {
			const BackgroundLayer& main = main_layer();
			app.bitmap_stage().set_camera(main.effective_scroll_x(), 0);
		}
#else
		(void)app;
#endif
	}

	/// Reenvía el `render` del juego (si lo implementa) y, en host/contrato, ejecuta la copia
	/// CPU de la ventana visible de cada capa en el framebuffer simulado (`CpuBlit`). En Amiga la
	/// composición la conduce `App::pump_scroll_layers` sobre `FlatScrollLayer` tras el `update`.
	/// \param app fachada del `App` del frame.
	void render(auto& app) {
		StageApp<decltype(app), ScrollStageHost> stage_app {app, *this};
		if constexpr (requires { m_game.render(stage_app); }) {
			m_game.render(stage_app);
		}
#if !defined(ENG_AMIGA)
		render_host();
		(void)app;
#endif
	}

	/// **Superficie de escenario actual** (`StageSurface`): ventana de la capa principal y cámara
	/// en píxeles de mundo (`effective_scroll_x`). Vacía/inválida si no hay capa registrada.
	/// \return superficie con `width`/`height` de la capa principal, `planes` de su bitmap y
	/// `camera_x` = scroll efectivo (`camera_y` = 0).
	[[nodiscard]] StageSurface surface() const noexcept {
		if (m_tilemap.valid()) {
			StageSurface s {};
			s.width = m_tilemap->view_w;
			s.height = m_tilemap->view_h;
			s.camera_x = m_tilemap->scroll_x;
			s.camera_y = m_tilemap->scroll_y;
			s.planes = m_tilemap->planes;
			return s;
		}
		if (m_layer_count == 0u) {
			return StageSurface {};
		}
		const BackgroundLayer& main = main_layer();
		StageSurface s {};
		s.width = main.view_w;
		s.height = main.view_h;
		s.camera_x = main.effective_scroll_x();
		s.camera_y = 0;
		s.planes = main.bitmap.planes();
		return s;
	}

	/// Registra el mundo DPF D de escenario (`StageTilemap`) que el host materializa en `init`.
	/// \param layer declaracion D del mundo (doble Tilemap, paleta y camara).
	/// \return `true` si `layer.valid()` y no habia otro tilemap registrado.
	[[nodiscard]] bool set_tilemap(StageTilemap& layer) noexcept {
		if (!layer.valid() || m_tilemap.valid()) {
			return false;
		}
		m_tilemap = Ref<StageTilemap> {layer};
		return true;
	}

	/// Da de alta o reemplaza un actor sprite HW D (`slot` 0..15, hoja 16x16x2 interleaved).
	/// En `init` queda pendiente hasta que el host materializa `TilemapWorld`; en `update` se
	/// aplica directo. \param slot indice fijo; \param sheet bitmap 16x16x2; \param x,y pantalla.
	/// \return `true` si la hoja es valida y el slot queda registrado.
	[[nodiscard]] bool add_sprite(eng::u8 slot, const eng::Bitmap& sheet, eng::s16 x,
				      eng::s16 y) noexcept {
#if defined(ENG_AMIGA)
		if (slot >= kMaxStageSprites || !sheet.valid()) {
			return false;
		}
		StageSpriteSlot& s = m_sprites[slot];
		s = StageSpriteSlot {};
		s.sheet = sheet;
		s.x = x;
		s.y = y;
		s.pending = true;
		if (m_tilemap_world.valid()) {
			return apply_sprite(slot);
		}
		return true;
#else
		(void)slot;
		(void)sheet;
		(void)x;
		(void)y;
		return false;
#endif
	}

	/// Mueve el actor sprite D `slot` a `(x,y)` de pantalla.
	/// \return `true` si el slot esta activo o pendiente.
	bool move_sprite(eng::u8 slot, eng::s16 x, eng::s16 y) noexcept {
#if defined(ENG_AMIGA)
		if (slot >= kMaxStageSprites) return false;
		StageSpriteSlot& s = m_sprites[slot];
		if (!s.active && !s.pending) return false;
		s.x = x;
		s.y = y;
		if (s.active && m_tilemap_world.valid()) {
			return m_tilemap_world->move_actor(s.actor, x, y);
		}
		return true;
#else
		(void)slot;
		(void)x;
		(void)y;
		return false;
#endif
	}

	/// Retira el actor sprite D `slot` del mundo.
	/// \return `true` si estaba activo.
	bool remove_sprite(eng::u8 slot) noexcept {
#if defined(ENG_AMIGA)
		if (slot >= kMaxStageSprites) return false;
		StageSpriteSlot& s = m_sprites[slot];
		bool ok = true;
		if (s.active && m_tilemap_world.valid()) ok = m_tilemap_world->remove_actor(s.actor);
		s = StageSpriteSlot {};
		return ok;
#else
		(void)slot;
		return false;
#endif
	}

	/// Registra una capa de fondo (`BackgroundLayer`) en la tabla fija del host. En host/contrato
	/// resuelve la estrategia con las capacidades simuladas (`CpuBlit`); en Amiga la primera capa
	/// se materializa en `init` sobre `BitmapStage` (las demás quedan para F3/DPF).
	/// \param layer capa del juego (válida: bitmap y ventana alineados; no se copia).
	/// \return `true` si quedó registrada; `false` si la capa no es válida, la tabla está llena
	/// o el resolvedor devuelve `None`.
	[[nodiscard]] bool add_background_layer(BackgroundLayer& layer) noexcept {
		if (m_layer_count >= kMaxLayers || !layer.valid()) {
			return false;
		}
		const BackgroundPlan plan = resolve_background_layer(layer, m_caps, 0u);
		if (plan.strategy == BackgroundStrategy::None) {
			return false;
		}
		m_layers[m_layer_count] = Ref<BackgroundLayer> {layer};
		m_plans[m_layer_count] = plan;
		++m_layer_count;
		return true;
	}

	/// Capacidades de efectos efectivas para el juego: en host/contrato las del framebuffer
	/// simulado; en Amiga las del backend del `App`.
	/// \tparam AppT tipo del `App` del frame.
	/// \param app aplicación del frame.
	/// \return `EffectCaps` del frontend.
	template <class AppT>
	[[nodiscard]] EffectCaps effect_caps(const AppT& app) const noexcept {
#if defined(ENG_AMIGA)
		return app.effect_caps();
#else
		(void)app;
		return host_caps();
#endif
	}

	/// Número de capas registradas.
	/// \return 0..`kMaxLayers`.
	[[nodiscard]] u8 layer_count() const noexcept { return m_layer_count; }

	/// Estrategia resuelta para la capa `index` (portable; en host `CpuBlit`).
	/// \param index índice 0..`layer_count()-1`.
	/// \return plan resuelto o `None` si el índice no existe.
	[[nodiscard]] BackgroundPlan layer_plan(u8 index) const noexcept {
		return index < m_layer_count ? m_plans[index] : BackgroundPlan {};
	}

#if !defined(ENG_AMIGA)
	/// **Framebuffer simulado del host** (solo host/contrato): `planes` planos interleaved de
	/// 40 bytes por fila y 256 filas, rellenado por `render` con la ventana de cada capa.
	static constexpr u16 kHostRowBytes = 40u;
	static constexpr u16 kHostHeight = 256u;
	static constexpr u8 kHostMaxPlanes = 6u;
	/// \return vista de solo lectura del framebuffer simulado (`kHostRowBytes * kHostMaxPlanes *
	/// kHostHeight` bytes).
	[[nodiscard]] Span<const u8> host_framebuffer() const noexcept {
		return Span<const u8> {m_host_fb, sizeof(m_host_fb)};
	}
	/// Planos con contenido escrito en el framebuffer simulado (máximo de las capas pintadas).
	/// \return número de planos activos (0..`kHostMaxPlanes`).
	[[nodiscard]] u8 host_framebuffer_planes() const noexcept { return m_host_fb_planes; }
#endif

private:
#if !defined(ENG_AMIGA)
	/// Capacidades del host de contrato: framebuffer por CPU, sin scroll hardware ni paleta.
	[[nodiscard]] static constexpr EffectCaps host_caps() noexcept {
		return EffectCaps {.palette_patch = true, .hardware_scroll = false, .framebuffer = true};
	}

	/// Copia la ventana visible de `layer` al framebuffer simulado (fallback `CpuBlit`): por
	/// cada píxel `x` de la ventana toma el píxel de mundo `effective_scroll_x() + x` del bitmap
	/// de la capa y lo escribe en `(x, y)` del framebuffer, con el orden de capas por `depth`.
	/// \param layer capa válida con bitmap en memoria legible.
	void blit_layer_host(const BackgroundLayer& layer) noexcept {
		const graphics::ChipBitmapView<PlaneTag> src = layer.bitmap.view();
		if (!src.valid()) {
			return;
		}
		const u16 planes = src.plane_count;
		if (planes > kHostMaxPlanes || layer.y < 0 || layer.view_w > kHostRowBytes * 8u ||
		    static_cast<s32>(layer.y) + layer.view_h > kHostHeight) {
			return;
		}
		if (planes > m_host_fb_planes) m_host_fb_planes = planes;
		const u32 world_x0 = static_cast<u32>(layer.effective_scroll_x() > 0
							     ? layer.effective_scroll_x()
							     : 0);
		const u32 src_row_stride = src.interleaved()
						   ? static_cast<u32>(src.row_bytes) * planes
						   : src.row_bytes;
		const ByteView<PlaneTag> s = src.planes.view();
		for (u16 row = 0u; row < layer.view_h; ++row) {
			const u32 dst_row = row + static_cast<u32>(layer.y);
			for (u16 x = 0u; x < layer.view_w; ++x) {
				const u32 wx = world_x0 + x;
				if (wx >= src.width) break;
				const u8 dst_mask = static_cast<u8>(0x80u >> (x & 7u));
				for (u16 p = 0u; p < planes; ++p) {
					const u32 s_off = src.interleaved()
								  ? row * src_row_stride + p * src.row_bytes
								  : p * src.row_bytes * src.height + row * src.row_bytes;
					const u32 d_off = dst_row * kHostRowBytes * kHostMaxPlanes +
							  p * kHostRowBytes + (x >> 3u);
					const bool bit =
						(s[s_off + (wx >> 3u)] &
						 static_cast<u8>(0x80u >> (wx & 7u))) != 0u;
					u8 v = m_host_fb[d_off];
					v = bit ? static_cast<u8>(v | dst_mask)
						: static_cast<u8>(v & static_cast<u8>(~dst_mask));
					m_host_fb[d_off] = v;
				}
			}
		}
	}

	/// Pinta las capas registradas en orden ascendente de `depth` (fondo a frente) en el
	/// framebuffer simulado (`CpuBlit`).
	void render_host() noexcept {
		for (u32 b = 0u; b < sizeof(m_host_fb); ++b) m_host_fb[b] = 0u;
		m_host_fb_planes = 0u;
		bool done[kMaxLayers] {};
		for (u8 n = 0u; n < m_layer_count; ++n) {
			u8 best = 0u;
			bool found = false;
			for (u8 j = 0u; j < m_layer_count; ++j) {
				if (done[j] || !m_layers[j].valid()) continue;
				if (!found || m_layers[j]->depth < m_layers[best]->depth) {
					best = j;
					found = true;
				}
			}
			if (!found) break;
			done[best] = true;
			if (m_plans[best].strategy == BackgroundStrategy::CpuBlit ||
			    m_plans[best].strategy == BackgroundStrategy::HardwareFineScroll) {
				blit_layer_host(*m_layers[best]);
			}
		}
	}
#endif

	/// Capa principal (menor `depth`) usada para configurar el motor y la cámara/superficie.
	/// \return referencia a la capa principal (requiere `m_layer_count > 0`).
	[[nodiscard]] const BackgroundLayer& main_layer() const noexcept {
		u8 best = 0u;
		for (u8 i = 1u; i < m_layer_count; ++i) {
			if (m_layers[i].valid() &&
			    (!m_layers[best].valid() || m_layers[i]->depth < m_layers[best]->depth)) {
				best = i;
			}
		}
		return *m_layers[best];
	}

#if defined(ENG_AMIGA)
	/// **Materializa la capa principal en `BitmapStage`** (Amiga): configura mundo/ventana/planos/
	/// paleta/fetch desde la capa y el display, arranca el escenario con `ScenePlan` de una capa
	/// (`Background`), copia el contenido del bitmap de la capa al bitmap del campo y fija la
	/// cámara. Reutiliza `App::bitmap_stage()`/`add_scroll_layer`/takeover del motor.
	/// \tparam AppT tipo del `App` del frame.
	/// \param app aplicación ya arrancada (memoria/displays listos).
	/// \return `true` si el escenario quedó listo y la copia del bitmap cupo.
	template <class AppT>
	[[nodiscard]] bool materialize(AppT& app) {
		if (m_layer_count == 0u) {
			return false;
		}
		const BackgroundLayer& main = main_layer();
		const graphics::ChipBitmapView<PlaneTag> src = main.bitmap.view();
		if (!src.valid() || src.width < main.view_w + 16u || src.height < main.view_h) {
			return false;
		}
		auto& stage = app.bitmap_stage();
		stage.config() = {
			.world_w = src.width,
			.world_h = src.height,
			.view_w = main.view_w,
			.view_h = main.view_h,
			.planes = src.plane_count,
			// DDF $30/$D0: 42 B para 320 px visibles (incluye la palabra de guarda del scroll fino).
			.fetch_bytes = static_cast<u16>(main.view_w / 8u + 2u),
			.palette = m_palette,
			.copper_bytes = 4096u,
		};
		stage.hud_config() = {};
		playfield::ScrollPlan scroll_plan {};
		scroll_plan.viewport_w = main.view_w;
		scroll_plan.viewport_h = main.view_h;
		scroll_plan.planes = src.plane_count;
		scene::ScenePlan<2u> plan {};
		(void)plan.add(scene::LayerRole::Background, {}, scroll_plan);
		if (!stage.begin(app, plan)) {
			return false;
		}
		if (!copy_layer_bitmap(src, stage.field().bitmap())) {
			return false;
		}
		stage.set_camera(main.effective_scroll_x(), 0);
		m_ready = true;
		return true;
	}

	/// Copia el bitmap de la capa (`ChipBitmapView` interleaved o planar) al bitmap interleaved
	/// del campo del `BitmapStage` (misma geometría; `dst.bytes()` es la memoria propia del
	/// escenario, garantizada en Chip por el motor).
	/// \param src bitmap de la capa (geometría/planos/layout de origen).
	/// \param dst bitmap del campo ya reservado por `FlatScrollLayer::begin`.
	/// \return `true` si geometría y planos coinciden y se copiaron todas las filas.
	[[nodiscard]] static bool copy_layer_bitmap(const graphics::ChipBitmapView<PlaneTag>& src,
						    gfx::Bitmap& dst) noexcept {
		if (!src.valid() || dst.width() != src.width || dst.height() != src.height ||
		    dst.planes() != src.plane_count ||
		    dst.layout() != graphics::PlaneLayout::Interleaved) {
			return false;
		}
		const Span<u8> d = dst.bytes();
		const ByteView<PlaneTag> s = src.planes.view();
		const u16 row_bytes = src.row_bytes;
		const u32 dst_row_stride = static_cast<u32>(dst.row_bytes()) * dst.planes();
		const u32 src_row_stride = src.interleaved()
						   ? static_cast<u32>(row_bytes) * src.plane_count
						   : row_bytes;
		for (u16 row = 0u; row < src.height; ++row) {
			for (u16 p = 0u; p < src.plane_count; ++p) {
				const u32 s_off = src.interleaved()
							  ? row * src_row_stride +
								    static_cast<u32>(p) * row_bytes
							  : static_cast<u32>(p) * row_bytes * src.height +
								    row * row_bytes;
				const u32 d_off = row * dst_row_stride +
						  static_cast<u32>(p) * dst.row_bytes();
				for (u16 b = 0u; b < row_bytes; ++b) {
					d[d_off + b] = s[s_off + b];
				}
			}
		}
		return true;
	}

	/// Registra el manifiesto de assets generado del juego (gancho débil `eng_game_register_assets`).
	/// \tparam AppT tipo del `App`.
	/// \param app aplicación del frame (se usa `game_assets()` si el backend lo expone).
	template <class AppT>
	void register_manifest_assets(AppT& app) noexcept {
		if (eng_game_register_assets == nullptr) {
			return;
		}
		if constexpr (requires { app.game_assets(); }) {
			(void)eng_game_register_assets(static_cast<void*>(&app.game_assets()));
		}
	}

	/// Instala los ganchos de frame del `App` (sondeo de entrada y overlay de host) con la misma
	/// cadencia que `GameApiHost`.
	/// \tparam AppT tipo del `App`.
	/// \param app aplicación del frame.
	template <class AppT>
	void install_hooks(AppT& app) noexcept {
		if constexpr (requires(AppT& a) { a.set_frame_hooks(typename AppT::FrameHooks {}); }) {
			typename AppT::FrameHooks hooks {};
			hooks.ctx = static_cast<void*>(this);
			hooks.before_update = &ScrollStageHost::before_update_thunk<AppT>;
			hooks.after_render = &ScrollStageHost::after_render_thunk<AppT>;
			app.set_frame_hooks(hooks);
		}
	}
	/// Thunk de `before_update`: sondea pad/ratón/teclado de plataforma en el `Input` D.
	/// \tparam AppT tipo del `App`.
	/// \param ctx instancia de `ScrollStageHost` (contexto opaco).
	template <class AppT>
	static void before_update_thunk(void* ctx) {
		auto& self = *static_cast<ScrollStageHost*>(ctx);
		auto& app = *static_cast<AppT*>(self.m_app);
		if constexpr (requires { app.input(); }) {
			::eng::amiga::poll_input(app.input());
			::eng::amiga::poll_mouse(app.input().mouse, self.m_mouse);
			::eng::amiga::poll_keyboard(self.m_keyboard);
			app.input().keys.pending = self.m_keyboard.pending;
			app.input().keys.held = self.m_keyboard.held;
		}
	}
	/// Thunk de `after_render`: actualiza la ventana de fps y dibuja el overlay de host.
	/// \tparam AppT tipo del `App`.
	/// \param ctx instancia de `ScrollStageHost` (contexto opaco).
	template <class AppT>
	static void after_render_thunk(void* ctx) {
		auto& self = *static_cast<ScrollStageHost*>(ctx);
		auto& app = *static_cast<AppT*>(self.m_app);
		if constexpr (requires(AppT& a) { a.debug(); }) {
			const u32 frame = app.frame();
			const u32 now = eng::debug::prof_clock();
			const bool draw_now = self.m_hud_ticks == kHudFirstDraw ||
					      (self.m_hud_ticks > kHudFirstDraw &&
					       ((self.m_hud_ticks - kHudFirstDraw) % kHudDrawInterval) == 0u);
			if (draw_now) {
				self.m_hud.draw(app.debug(), self.m_label.c_str(), self.m_version,
						frame, now);
			} else {
				self.m_hud.tick(frame, now);
			}
			++self.m_hud_ticks;
		}
	}
	static constexpr u32 kHudFirstDraw = 60u;  ///< primer frame con ventana de fps real.
	static constexpr u32 kHudDrawInterval = 128u; ///< frames entre redibujados del overlay.
#endif

#if defined(ENG_AMIGA)
	/// Fila de tile del mapa de fondo (`map`/PF1) leida del banco D contiguo `[tile][line][plane]`.
	/// \param glyph indice de glifo 0..15.
	/// \param variant variante de tile 0..3.
	/// \param row fila dentro del tile 0..15.
	/// \param plane plano 0..2.
	/// \return palabra de bits de la fila/plano.
	static eng::u16 stage_bg_row(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane) noexcept {
		const eng::playfield::TilemapView& v = *s_tilemap_bg;
		const eng::u16 id = static_cast<eng::u16>((glyph & 15u) | ((variant & 3u) << 4u));
		return v.bank[id * v.bank_stride_words + static_cast<eng::u32>(row & 15u) * 3u + (plane & 3u)];
	}
	/// Fila de tile del mapa de primer plano (`map2`/PF2) desde el banco D contiguo.
	/// \param glyph indice de glifo 0..15.
	/// \param variant variante de tile 0..3.
	/// \param row fila dentro del tile 0..15.
	/// \param plane plano 0..2.
	/// \return palabra de bits de la fila/plano.
	static eng::u16 stage_fg_row(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane) noexcept {
		const eng::playfield::TilemapView& v = *s_tilemap_fg;
		const eng::u16 id = static_cast<eng::u16>((glyph & 15u) | ((variant & 3u) << 4u));
		return v.bank[id * v.bank_stride_words + static_cast<eng::u32>(row & 15u) * 3u + (plane & 3u)];
	}
	/// Registra el visual/actor pendiente de `slot` en el `TilemapWorld` ya materializado.
	/// \param slot indice 0..15.
	/// \return `true` si la hoja 16x16x2 es valida y el actor se creo.
	[[nodiscard]] bool apply_sprite(eng::u8 slot) {
		if (slot >= kMaxStageSprites || !m_tilemap_world.valid()) return false;
		StageSpriteSlot& s = m_sprites[slot];
		if (!s.pending || !s.sheet.valid()) return false;
		const auto view = s.sheet.view();
		if (!view.valid() || view.width != 16u || view.plane_count != 2u ||
		    !view.interleaved() || view.height == 0u || (view.height & 15u) != 0u ||
		    view.height > 128u) {
			return false;
		}
		const eng::u16 frames = static_cast<eng::u16>(view.height / 16u);
		eng::graphics::Visual v {};
		v.pixels = eng::Span<const eng::u16> {
			reinterpret_cast<const eng::u16*>(view.cdata()), view.byte_count() / 2u};
		v.w = 16u;
		v.h = 16u;
		v.bitplanes = 2u;
		v.layout = eng::graphics::VisualLayout::InterleavedDma;
		v.frame_count = static_cast<eng::u8>(frames > 255u ? 255u : frames);
		v.frame_stride = 16u * 4u;
		const eng::scene::VisualId vid = m_tilemap_world->add_visual(v);
		if (!vid.valid()) return false;
		eng::scene::SpriteDesc desc {};
		desc.content = eng::scene::SpriteVisualRef::simple(vid);
		desc.hint.policy = eng::scene::SpritePolicy::Sprite;
		desc.x = s.x;
		desc.y = s.y;
		const eng::scene::SpriteId aid = m_tilemap_world->add_actor(desc);
		if (!aid.valid()) return false;
		s.visual = vid;
		s.actor = aid;
		s.active = true;
		s.pending = false;
		return true;
	}
	/// Materializa la declaracion D `StageTilemap` en un `TilemapWorld` DPF 3+3 propiedad del `App`.
	/// \tparam AppT tipo del `App`.
	/// \param app aplicacion ya arrancada.
	/// \return `true` si el mundo arranco con plan DPF de dos capas.
	template <class AppT>
	[[nodiscard]] bool materialize_tilemap(AppT& app) {
		StageTilemap& tm = *m_tilemap;
		const auto& bg = tm.background.view();
		const auto& fg = tm.foreground.view();
		s_tilemap_bg = eng::Ref<const eng::playfield::TilemapView> {&bg};
		s_tilemap_fg = eng::Ref<const eng::playfield::TilemapView> {&fg};
		StageTilemapWorld& world = app.template own_world<StageTilemapWorld>();
		auto& cfg = world.config();
		cfg.fetch_mode = 0u;
		cfg.y_mode = eng::playfield::AxisPolicy::Ring;
		cfg.direction = eng::playfield::DirectionPolicy::Bidirectional;
		cfg.max_step = 2u;
		cfg.map.cells = eng::Span<const eng::u16> {bg.tiles, static_cast<eng::usize>(bg.cols) * bg.rows};
		cfg.map.width = bg.cols;
		cfg.map.height = bg.rows;
		cfg.map.wrap_x = 0u;
		cfg.map.wrap_y = 0u;
		cfg.map.edge_tile = 0u;
		cfg.map.empty_tile = tm.background_empty_tile;
		cfg.map2.cells = eng::Span<const eng::u16> {fg.tiles, static_cast<eng::usize>(fg.cols) * fg.rows};
		cfg.map2.width = fg.cols;
		cfg.map2.height = fg.rows;
		cfg.map2.wrap_x = 0u;
		cfg.map2.wrap_y = 0u;
		cfg.map2.edge_tile = 0u;
		cfg.map2.empty_tile = tm.foreground_empty_tile;
		cfg.tileset_count = tm.tileset_count;
		cfg.fg_row_fn = &ScrollStageHost::stage_bg_row;
		cfg.bg_row_fn = &ScrollStageHost::stage_fg_row;
		m_tilemap_bg_blocks = eng::playfield::xlimited_build_blocks_bitmap_from_planar(
			app.memory_manager(), tm.planes, tm.tile_w, tm.tile_h, tm.tileset_count,
			bg.bank, bg.bank_stride_words);
		m_tilemap_fg_blocks = eng::playfield::xlimited_build_blocks_bitmap_from_planar(
			app.memory_manager(), tm.planes, tm.tile_w, tm.tile_h, tm.tileset_count,
			fg.bank, fg.bank_stride_words);
		if (!m_tilemap_bg_blocks.valid() || !m_tilemap_fg_blocks.valid()) {
			return false;
		}
		cfg.blocks_prebuilt = m_tilemap_bg_blocks.data();
		cfg.blocks_prebuilt_size = static_cast<eng::u32>(m_tilemap_bg_blocks.size());
		cfg.blocks_prebuilt2 = m_tilemap_fg_blocks.data();
		cfg.blocks_prebuilt2_size = static_cast<eng::u32>(m_tilemap_fg_blocks.size());
		cfg.sprite_data_bytes = 64u;
		eng::playfield::ScrollPlan layer {};
		layer.viewport_w = tm.view_w;
		layer.viewport_h = tm.view_h;
		layer.tile_w = tm.tile_w;
		layer.tile_h = tm.tile_h;
		layer.planes = tm.planes;
		layer.display_height = tm.ring_height;
		layer.tilemap.palette = tm.palette.words();
		eng::scene::ScenePlan<2u> plan {};
		(void)plan.add(eng::scene::LayerRole::Background, eng::scene::LayerPlacement {}, layer);
		(void)plan.add(eng::scene::LayerRole::Foreground, eng::scene::LayerPlacement {0u, 0u, 2u}, layer);
		if (!world.begin(app, plan)) {
			return false;
		}
		world.set_camera(tm.scroll_x, tm.scroll_y);
		m_tilemap_world = eng::Ref<StageTilemapWorld> {&world};
		m_dpf = true;
		m_ready = true;
		for (eng::u8 i = 0u; i < kMaxStageSprites; ++i) {
			if (m_sprites[i].pending && !apply_sprite(i)) {
				return false;
			}
		}
		return true;
	}
	static inline eng::Ref<const eng::playfield::TilemapView> s_tilemap_bg {}; ///< Vista D del mapa de fondo.
	static inline eng::Ref<const eng::playfield::TilemapView> s_tilemap_fg {}; ///< Vista D del mapa de primer plano.
#endif

	Game& m_game;                            ///< juego observado (no propietario).
	Ref<BackgroundLayer> m_layers[kMaxLayers] {}; ///< capas registradas (no propietarias).
	BackgroundPlan m_plans[kMaxLayers] {};   ///< estrategia resuelta por capa.
	u8 m_layer_count = 0u;                   ///< capas registradas (0..`kMaxLayers`).
	Ref<StageTilemap> m_tilemap {};          ///< mundo DPF D declarado por el juego (opcional).
#if defined(ENG_AMIGA)
	eng::Ref<StageTilemapWorld> m_tilemap_world {}; ///< mundo DPF propiedad del `App` (no propietario).
	StageSpriteSlot m_sprites[kMaxStageSprites] {}; ///< actores sprite D (slots 0..15).
	eng::Block<eng::TileBankTag> m_tilemap_bg_blocks {}; ///< banco interleaved PF1 (vive en el host).
	eng::Block<eng::TileBankTag> m_tilemap_fg_blocks {}; ///< banco interleaved PF2 (vive en el host).
#endif
	PaletteWords m_palette {};               ///< paleta del display (32 colores RGB444).
	EffectCaps m_caps {};                    ///< capacidades del frontend (backend o host).
	util::TextLine<40> m_label {};           ///< etiqueta "NOMBRE número" del overlay.
	debug::Version m_version {};             ///< versión mostrada (major/minor del display).
#if defined(ENG_AMIGA)
	void* m_app = nullptr;                   ///< `App` concreto del juego (contexto de thunks).
	u32 m_hud_ticks = 0u;                    ///< frames procesados para la cadencia del overlay.
	amiga::MousePollState m_mouse {};        ///< contador anterior para deltas del ratón.
	amiga::KeyboardState m_keyboard {};      ///< estado del teclado sintético.
	debug::HostHud m_hud {};                 ///< ventana de fps y línea del overlay de host.
	bool m_ready = false;                    ///< escenario materializado (`BitmapStage.begin` o DPF).
	bool m_dpf = false;                      ///< el juego materializó un motor DPF (`stage_begin_dpf`).
#else
	u8 m_host_fb[kHostRowBytes * kHostHeight * kHostMaxPlanes] {}; ///< framebuffer simulado.
	u8 m_host_fb_planes = 0u;                ///< planos escritos en el framebuffer simulado.
#endif
};

} // namespace eng::detail

namespace eng {

/// **Arranque de un juego D con escenario de scroll** (`run_stage_game`): variante de `run_game`
/// que conduce un juego con `StageSurface`/`BackgroundLayer` a través de `ScrollStageHost`
/// (F1 sobre `BitmapStage`/`FlatScrollLayer` en Amiga; host simulado con `CpuBlit` en contrato).
/// En Amiga fija el layout del display a `Interleaved` (como `run_game`) y conduce el bucle con
/// `run_demo` en espera `Active`; en host/contrato ejecuta `detail::kHostContractFrames` frames
/// con `HostBackend`. No cambia `run_game` ni el camino planar.
/// \tparam Game tipo del juego de escenario (`init`/`update`/`render` opcionales que reciben
/// `auto& app`, el mismo *duck typing* que `run_game`).
/// \param game instancia del juego (la posee el `main`; debe sobrevivir a la llamada).
/// \param display descripción declarativa del display (geometría/paleta del contrato D).
/// \return código de salida para `main` (0 en el camino normal de host; en Amiga lo fija el
/// bootstrap de plataforma).
template <class Game>
int run_stage_game(Game& game, const GameDisplay& display) {
	detail::ScrollStageHost<Game> host {game, &display};
#if defined(ENG_AMIGA)
	// El display base del `App::start` se declara con el layout interleaved del contrato D; la
	// escena real de la capa la compone `BitmapStage.begin` (FlatScrollLayer) con su takeover.
	GameDisplay resolved = display;
	resolved.layout = eng::graphics::PlaneLayout::Interleaved;
	return ::eng::amiga::run_demo(host, resolved, ::eng::amiga::VblankWait::Active);
#else
	detail::HostBackend backend {};
	App<detail::HostBackend, detail::ScrollStageHost<Game>> app {backend, host};
	host.prestart(app);
	(void)app.set_display(display);
	app.run(detail::kHostContractFrames);
	return 0;
#endif
}

} // namespace eng
