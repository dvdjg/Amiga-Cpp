#pragma once

/// \file level_presenter.hpp
/// **Presenter autónomo de un nivel Tiled** (`eng::playfield::LevelPresenter`):
/// posee el `eng::Level`, su `XlimitedScene` y el adaptador `ScrollLayer`, de
/// modo que `App::add_level` arranca y conduce el nivel completo sin que el
/// juego monte la escena ni el adaptador.
///
/// El llamador conserva la propiedad de los assets externos: banco de tiles
/// (`blocks_prebuilt`), paleta, frames/máscaras de animación y el `MapBundle`.
/// El presenter **sí posee** el `Level`, el `TileAnimator` y la escena; su vida
/// debe cubrir la del `App`.
///
/// ```cpp
/// playfield::LevelPresenter<kScrollConsts, eng::amiga::AmigaBackend> presenter;
/// presenter.open({kMapBundle, sizeof(kMapBundle)});
/// presenter.config().blocks_prebuilt = kTileBank;
/// presenter.config().blocks_prebuilt_size = kTileBankBytes;
/// presenter.config().palette = kPalette;
/// app.add_level(presenter);   // begin + frame por App
/// ```

#include <eng/core/types/span.hpp>
#include <eng/field/scroll_layer.hpp>
#include <eng/field/tile_animation.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/field/xlimited_scroll_layer.hpp>
#include <eng/level.hpp>
#include <eng/map/shadow_layer.hpp>
#include <eng/map/tile_page_prefetcher.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {

/// Pase opcional de actores y post-actores para un `LevelPresenter`.
/// El juego implementa `draw_actors` sobre el plan y puede llamar a
/// `Level::present_live_layers`/`after_actors`; el presenter ejecuta el plan
/// antes de componer el campo.
/// \tparam Scene tipo de `XlimitedScene` del presenter.
template <class Scene>
class LevelFramePass {
public:
	/// Dibuja actores y/o capas vivas en `plan`.
	/// \param plan plan del frame, ya limpio por el presenter.
	/// \param level nivel abierto (cámara, objetos, capas).
	/// \param scene escena/presenter del nivel.
	/// \return `false` si el pase no pudo completarse.
	virtual bool draw_actors(graphics::FramePlan& plan, eng::Level& level, Scene& scene) = 0;
	/// Pase después de actores (occluders/capas sucias).
	/// \param plan plan donde encolar los blits; el presenter lo ejecutará.
	/// \param level nivel abierto.
	/// \param scene escena/presenter del nivel.
	/// \param dirty rectángulos sucios del frame (puede estar vacío).
	/// \return `false` si el pase no pudo completarse.
	virtual bool after_actors(graphics::FramePlan& plan, eng::Level& level, Scene& scene,
				  Span<const graphics::DirtyRect> dirty) {
		(void)plan; (void)level; (void)scene; (void)dirty;
		return true;
	}

protected:
	~LevelFramePass() = default;
};

/// Presenter de nivel que posee `Level` + `XlimitedScene` + adaptador.
/// \tparam SC constantes de geometría del scroll (NTTP).
/// \tparam Backend backend concreto de la plataforma.
template <ScrollConsts SC, class Backend>
class LevelPresenter final : public ScrollLayer<Backend> {
public:
	using Scene = XlimitedScene<SC, eng::Level::LayerView>;
	using Config = XlimitedSceneConfigT<eng::Level::LayerView>;

	constexpr LevelPresenter() noexcept
		: m_level(&m_owned_level), m_scene(&m_owned_scene),
		  m_driver(m_owned_scene) {}

	/// Presenter sobre un `Level` y una `XlimitedScene` ya creados por el juego.
	/// El llamador conserva el arranque/pre-scroll de la escena; `begin` no
	/// vuelve a hacer fill/compose. Pensado para demos con save-under/animator
	/// propio que quieren el mismo pase de actores y `after_actors`.
	/// \param level nivel abierto; debe sobrevivir al presenter.
	/// \param scene escena ya configurada/arrancada; debe sobrevivir al presenter.
	explicit LevelPresenter(eng::Level& level, Scene& scene) noexcept
		: m_level(&level), m_scene(&scene), m_driver(m_owned_scene) {
		m_external = true;
	}

	/// Abre el bundle y fija la geometría inicial de la escena. El llamador debe
	/// completar `config()` con banco/paleta antes de registrar el presenter.
	/// \param bytes bundle completo; debe sobrevivir al presenter.
	/// \param options viewport y política de cámara.
	/// \return `false` si el bundle no es válido.
	[[nodiscard]] bool open(eng::Span<const eng::u8> bytes,
				eng::LevelOpenOptions options = {}) noexcept {
		if (m_external) return m_level->valid();
		if (!m_level->open(bytes, options)) return false;
		m_config.viewport_w = options.viewport_w;
		m_config.viewport_h = options.viewport_h;
		m_config.tile_width = m_level->asset().tile_width();
		m_config.tile_height = m_level->asset().tile_height();
		m_config.planes = m_level->asset().planes();
		m_config.tileset_count = m_level->asset().tile_count();
		m_config.map = m_level->base();
		return true;
	}

	/// Estado mutable de la escena; el juego rellena banco/paleta/animador y
	/// opciones de composición antes de `App::add_level`.
	[[nodiscard]] Config& config() noexcept { return m_config; }
	[[nodiscard]] const Config& config() const noexcept { return m_config; }
	[[nodiscard]] eng::Level& level() noexcept { return *m_level; }
	[[nodiscard]] const eng::Level& level() const noexcept { return *m_level; }
	[[nodiscard]] Scene& scene() noexcept { return *m_scene; }
	[[nodiscard]] const Scene& scene() const noexcept { return *m_scene; }

	/// Configura el animador desde el chunk EANM del bundle y lo liga al nivel. El
	/// `TileAnimator` (~15 KB) lo aporta y posee el juego (como en `eng::Level`), de modo
	/// que un nivel sin tiles animados no paga esa tabla en el presenter.
	/// \param animator animador del juego; debe sobrevivir al presenter.
	/// \param sheet banco planar de frames en Chip.
	/// \param masks banco de máscaras en Chip.
	/// \return `false` si no hay tablas o el animador rechaza la geometría.
	[[nodiscard]] bool configure_animator(eng::playfield::TileAnimator& animator,
					      eng::ChipView<eng::PatternTag> sheet,
					      eng::ChipView<eng::MaskTag> masks) noexcept {
		if (!m_level->configure_animator(animator, sheet, masks)) return false;
		m_config.animator = animator;
		return true;
	}

	/// Liga un prefetcher de páginas y su presupuesto por frame.
	void bind_page_prefetcher(eng::map::TilePagePrefetcher& prefetcher,
				  eng::u16 words_per_frame = 256u) noexcept {
		m_prefetcher = prefetcher;
		m_page_budget_words = words_per_frame;
	}

	/// Instala un pase de actores opcional. El pase debe sobrevivir al presenter.
	/// \param pass pase de actores/capas; `{}` lo desactiva.
	void set_frame_pass(eng::Ref<LevelFramePass<Scene>> pass) noexcept { m_pass = pass; }
	[[nodiscard]] constexpr bool has_frame_pass() const noexcept { return m_pass.valid(); }
	/// Plan del último pase de actores/post-actores (telemetría).
	/// \return vista const del plan; válida hasta el siguiente `frame`.
	[[nodiscard]] const graphics::FramePlan& actor_plan() const noexcept {
		return m_scene->scratch_plan();
	}

	/// Liga una máscara de sombra 1bpp y su recorte dentro del ring. El
	/// presenter la aplica una vez en `begin`, después del fill y antes de
	/// publicar el frame.
	/// \param mask máscara keep; debe sobrevivir al presenter.
	/// \param src_x columna de la máscara (múltiplo de 16).
	/// \param src_y fila superior de la máscara.
	/// \param route `Cpu` (sombra negra) o `EhbHalfBright` (plano 5 EHB).
	void bind_shadow(const eng::map::ShadowMaskView& mask, s16 src_x = 0,
			 s16 src_y = 0,
			 eng::map::ShadowMaskRoute route = eng::map::ShadowMaskRoute::Cpu) noexcept {
		m_shadow = mask;
		m_shadow_x = src_x;
		m_shadow_y = src_y;
		m_shadow_route = route;
		m_level->bind_shadow(mask, src_x, src_y, route);
	}

	/// Si la escena externa ya tiene cámara/ring fijos, evita `advance_layer`
	/// por frame. Solo aplica al constructor de escena externa.
	/// \param on `true` para no avanzar scroll.
	void set_static_display(bool on) noexcept { m_static_display = on; }
	/// Si el display/Copperlist es fijo, evita recomponer/instalar por frame.
	/// \param on `true` para no llamar a `compose`/`install`.
	void set_compose_each_frame(bool on) noexcept { m_compose_each_frame = on; }

	/// Cámara que sigue la escena; `x`/`y` deben sobrevivir al presenter.
	/// \param x puntero a la coordenada X (puede ser null para no seguir X).
	/// \param y puntero a la coordenada Y (puede ser null).
	void track_camera(const eng::s32* x, const eng::s32* y = nullptr) noexcept {
		m_scene->track_camera(x, y);
		if (m_external) m_scene->sync_camera();
	}

	/// Arranca escena y display; lo invoca `App::add_level`.
	/// \param memory gestor de memoria del `App`.
	/// \param backend backend ya inicializado.
	/// \return `false` si la escena no puede reservar/componer.
	[[nodiscard]] bool begin(MemoryManager& memory, Backend& backend) noexcept override {
		if (m_external) return true;
		m_scene->set_config(m_config);
		if (!m_driver.begin(memory, backend)) return false;
		if (m_shadow.valid()) {
			// La sombra se materializa una vez. La ruta CPU admite cualquier
			// recorte; EHB activa el plano 5 sin tocar los colores base.
			const auto& target = m_scene->sprite_context().targets[0];
			const bool painted = m_shadow_route == eng::map::ShadowMaskRoute::EhbHalfBright
				? eng::map::ShadowMaskLayer::paint_cpu_ehb_halfbright(
					target, m_shadow, m_shadow_x, m_shadow_y)
				: eng::map::ShadowMaskLayer::paint_cpu(
					target, m_shadow, m_shadow_x, m_shadow_y);
			if (!painted) return false;
		}
		return true;
	}

	/// Conduce un frame. Sin pase, delega en el adaptador autónomo; con pase,
	/// avanza el scroll, ejecuta actores, `after_actors`, compone e instala.
	/// \param backend backend del `App`.
	void frame(Backend& backend) noexcept override {
		if (m_prefetcher.valid()) (void)m_prefetcher->step(m_page_budget_words);
		m_frame_ok = false;
		if (m_external) {
			if (!m_static_display && !m_scene->advance_layer(backend)) return;
			if (!m_pass.valid()) {
				m_frame_ok = true;
				return;
			}
			graphics::FramePlan& plan = m_scene->scratch_plan();
			plan.clear();
			if (!m_pass->draw_actors(plan, *m_level, *m_scene)) return;
			if (plan.blit_job_count() != 0u &&
			    !backend.execute_frame_plan(plan)) return;
			plan.clear();
			if (!m_pass->after_actors(plan, *m_level, *m_scene, {})) return;
			if (plan.blit_job_count() != 0u &&
			    !backend.execute_frame_plan(plan)) return;
			if (m_compose_each_frame) {
				if (!m_scene->compose()) return;
				m_scene->install(backend);
			}
			m_frame_ok = true;
			return;
		}
		if (!m_pass.valid()) {
			m_driver.frame(backend);
			m_frame_ok = true;
			return;
		}
		if (!m_scene->advance_layer(backend)) return;
		graphics::FramePlan& plan = m_scene->scratch_plan();
		plan.clear();
		if (!m_pass->draw_actors(plan, *m_level, *m_scene)) return;
		if (plan.blit_job_count() != 0u && !backend.execute_frame_plan(plan)) return;
		plan.clear();
		if (!m_pass->after_actors(plan, *m_level, *m_scene, {})) return;
		if (plan.blit_job_count() != 0u && !backend.execute_frame_plan(plan)) return;
		if (!m_scene->compose()) return;
		m_scene->install(backend);
		m_frame_ok = true;
	}

	/// Compone e instala bajo demanda cuando `frame` no compone cada frame.
	/// \param backend backend del `App`.
	/// \return `false` si la Copperlist no se pudo recomponer.
	[[nodiscard]] bool compose(Backend& backend) noexcept {
		if (!m_scene->compose()) return false;
		m_scene->install(backend);
		return true;
	}

	/// Resultado del último `frame`.
	/// \return `false` si el scroll, un pase o el Blitter falló.
	[[nodiscard]] bool last_frame_ok() const noexcept { return m_frame_ok; }

	/// Número de vistas de banda que el presenter aporta al `App` (1 o 2).
	/// \return 1 en single, 2 en dual playfield.
	[[nodiscard]] eng::u8 band_view_count() const noexcept override {
		if (m_external) return m_scene->config().dpf.enabled ? 2u : 1u;
		return m_driver.band_view_count();
	}
	/// Vista de hardware de la banda `i` para `App::scene_layout`.
	/// \param i ?ndice de banda (0 = PF1; 1 = PF2 en dual).
	/// \return vista del campo; vacía si `i` no existe.
	[[nodiscard]] PlayfieldHardwareView band_view(eng::u8 i) const noexcept override {
		if (!m_external) return m_driver.band_view(i);
		if (i == 0u) return m_scene->bg().hardware_view();
		return m_scene->config().dpf.fg_canvas ? m_scene->canvas_fg().hardware_view()
						      : m_scene->fg().hardware_view();
	}

private:
	eng::Level m_owned_level {};
	Scene m_owned_scene {};
	eng::Level* m_level = &m_owned_level;
	Scene* m_scene = &m_owned_scene;
	XlimitedScrollLayer<Scene, Backend> m_driver;
	Config m_config {};
	eng::Ref<LevelFramePass<Scene>> m_pass {}; ///< pase opcional de actores.
	eng::map::ShadowMaskView m_shadow {}; ///< sombra 1bpp opcional.
	s16 m_shadow_x = 0;
	s16 m_shadow_y = 0;
	eng::map::ShadowMaskRoute m_shadow_route = eng::map::ShadowMaskRoute::Cpu;
	eng::Ref<eng::map::TilePagePrefetcher> m_prefetcher {};
	eng::u16 m_page_budget_words = 256u;
	bool m_external = false;
	bool m_static_display = false;
	bool m_compose_each_frame = true;
	bool m_frame_ok = true; ///< resultado del último `frame`.
};

} // namespace eng::playfield
