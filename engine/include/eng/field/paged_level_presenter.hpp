#pragma once

/// \file paged_level_presenter.hpp
/// Presenter m├¡nimo para mapas Tiled con **p├íginas en slots**. Usa
/// `PagedLayerView` como `TileMap`; el llamador aporta banco/slots y puede
/// conectar un `TilePagePrefetcher`. No incluye actores ni capas vivas: es la
/// base de la demo 213.

#include <eng/field/scroll_layer.hpp>
#include <eng/field/xlimited_scene.hpp>
#include <eng/field/xlimited_scroll_layer.hpp>
#include <eng/level.hpp>
#include <eng/map/paged_layer_view.hpp>
#include <eng/map/tile_page_prefetcher.hpp>
#include <eng/map/tile_page_slots.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {

/// Presenter paginado.
/// \tparam SC constantes de geometr├¡a del scroll.
/// \tparam Backend backend concreto de plataforma.
template <ScrollConsts SC, class Backend>
class PagedLevelPresenter final : public ScrollLayer<Backend> {
public:
	using MapView = eng::map::PagedLayerView;
	using Scene = XlimitedScene<SC, MapView>;
	using Config = XlimitedSceneConfigT<MapView>;

	PagedLevelPresenter() noexcept : m_driver(m_scene) {}

	/// Abre el bundle y prepara la vista paginada.
	/// \param bytes bundle completo.
	/// \param options viewport/wrap/arenas.
	/// \param slot_count slots f├¡sicos del banco.
	/// \param placeholder tile para p├íginas ausentes.
	/// \param page_tiles override de tiles por p├ígina; 0 = el del bundle.
	[[nodiscard]] bool open(eng::Span<const eng::u8> bytes,
				eng::LevelOpenOptions options = {},
				eng::u16 slot_count = eng::map::TilePageSlots::kMaxSlots,
				eng::u16 placeholder = 0u, eng::u16 page_tiles = 0u) noexcept {
		if (!m_level.open(bytes, options)) return false;
		if (page_tiles != 0u) m_level.pages().configure(m_level.asset().tile_count(), page_tiles);
		eng::u16 usable_slots = slot_count;
		if (usable_slots > m_level.pages().page_count()) {
			usable_slots = m_level.pages().page_count();
		}
		m_slots.configure(m_level.pages().page_count(), usable_slots, m_level.pages().page_tiles());
		m_map = MapView {m_level.asset(), 0u, m_level.pages(), m_slots, placeholder};
		m_config.viewport_w = options.viewport_w;
		m_config.viewport_h = options.viewport_h;
		m_config.tile_width = m_level.asset().tile_width();
		m_config.tile_height = m_level.asset().tile_height();
		m_config.planes = m_level.asset().planes();
		m_config.tileset_count = m_level.asset().tile_count();
		m_config.map = m_map;
		return true;
	}

	[[nodiscard]] Config& config() noexcept { return m_config; }
	[[nodiscard]] const Config& config() const noexcept { return m_config; }
	[[nodiscard]] eng::Level& level() noexcept { return m_level; }
	[[nodiscard]] const eng::Level& level() const noexcept { return m_level; }
	[[nodiscard]] eng::map::TilePageSlots& slots() noexcept { return m_slots; }
	[[nodiscard]] const eng::map::TilePageSlots& slots() const noexcept { return m_slots; }
	[[nodiscard]] MapView& map() noexcept { return m_map; }
	[[nodiscard]] const MapView& map() const noexcept { return m_map; }

	/// Escena interna; permite configuraci├│n avanzada.
	[[nodiscard]] Scene& scene() noexcept { return m_scene; }
	[[nodiscard]] const Scene& scene() const noexcept { return m_scene; }
	/// C├ímara que sigue la escena; los punteros deben sobrevivir.
	void track_camera(const eng::s32* x, const eng::s32* y = nullptr) noexcept {
		m_scene.track_camera(x, y);
	}

	/// Liga el prefetcher; debe sobrevivir al presenter.
	void bind_page_prefetcher(eng::map::TilePagePrefetcher& prefetcher,
				  eng::u16 words_per_frame = 256u) noexcept {
		m_prefetcher = prefetcher;
		m_page_budget_words = words_per_frame;
	}

	/// Arranca escena y display.
	/// \param memory gestor de memoria del `App`.
	/// \param backend backend inicializado.
	/// \return `false` si la escena no puede reservar/componer.
	[[nodiscard]] bool begin(MemoryManager& memory, Backend& backend) noexcept override {
		m_begin_stage = 0u;
		m_scene.set_config(m_config);
		auto started = m_scene.begin_checked(memory, m_config);
		if (!started) { m_begin_result = started.error(); m_begin_stage = 1u; return false; }
		m_scene.bg().set_camera(0, 0);
		// Plan de `fill` de un solo uso (no se guarda en el presenter: ~17 KB menos).
		graphics::FramePlan plan {};
		if (!m_scene.fill(backend, plan)) { m_begin_stage = 2u; return false; }
		if (!m_scene.compose()) { m_begin_stage = 3u; return false; }
		m_scene.takeover(backend);
		m_begin_stage = 4u;
		return true;
	}

	/// Conduce un frame y avanza el prefetcher.
	/// \param backend backend del `App`.
	void frame(Backend& backend) noexcept override {
		if (m_prefetcher.valid()) (void)m_prefetcher->step(m_page_budget_words);
		m_driver.frame(backend);
	}

	/// N├║mero de vistas de banda del presenter.
	/// \return 1 en single o 2 en DPF.
	[[nodiscard]] eng::u8 band_view_count() const noexcept override {
		return m_driver.band_view_count();
	}
	/// Vista de hardware de la banda `i`.
	/// \param i ├¡ndice de banda.
	/// \return vista del campo o vac├¡a.
	[[nodiscard]] PlayfieldHardwareView band_view(eng::u8 i) const noexcept override {
		return m_driver.band_view(i);
	}

	/// Etapa alcanzada por `begin`: 0 sin iniciar, 1 escena, 2 fill, 3 compose, 4 ok.
	[[nodiscard]] constexpr eng::u8 begin_stage() const noexcept { return m_begin_stage; }
	/// Error de `begin_checked` cuando la etapa es 1.
	[[nodiscard]] constexpr eng::Result begin_result() const noexcept { return m_begin_result; }
private:
	eng::Level m_level {};
	eng::map::TilePageSlots m_slots {};
	MapView m_map {};
	Scene m_scene {};
	XlimitedScrollLayer<Scene, Backend> m_driver;
	Config m_config {};
	eng::Ref<eng::map::TilePagePrefetcher> m_prefetcher {};
	eng::u8 m_begin_stage = 0u;
	eng::Result m_begin_result = eng::Result::Ok;
	eng::u16 m_page_budget_words = 256u;
};

} // namespace eng::playfield
