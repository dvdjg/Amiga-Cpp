#pragma once

/// \file level.hpp
/// **Fachada de contenido de un nivel Tiled** (`eng::Level`): abre y valida el
/// `MapBundle`, expone cámara, capas, objetos, colisión, animación y stats.
/// `LevelPresenter` es el presenter opcional; `Level` no incluye backend ni display.
///
/// El bundle y las tablas externas deben sobrevivir al nivel. Los polígonos y
/// los objetos EOBJ usan arenas del llamador; un bundle con EOBJ exige las
/// cuatro arenas de objetos y un bundle con EPOL exige arena de polígonos.
/// Sin ellas, `open` falla con `ObjectCapacity` o `PolygonCapacity`.
///
/// \code
/// eng::LevelOpenOptions options {};
/// options.polygon_storage = {polygons, polygon_count};
/// options.polygon_vertices = {vertices, vertex_count};
/// if (!level.open({kMapBundle, sizeof(kMapBundle)}, options)) return;
/// level.camera().move_by(2, 0);
/// if (level.cell_solid_at(cell_x, cell_y)) { ... }
/// \endcode

#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/array.hpp>
#include <eng/core/util/string_view.hpp>
#include <eng/map/asset.hpp>
#include <eng/map/animation_asset.hpp>
#include <eng/map/collision.hpp>
#include <eng/map/objects.hpp>
#include <eng/map/gameplay.hpp>
#include <eng/map/level_assets.hpp>
#include <eng/map/shape_grid.hpp>
#include <eng/map/polygon_collision.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/map/shadow_layer.hpp>
#include <eng/map/tile_pages.hpp>
#include <eng/map/level_types.hpp>
#include <eng/field/tile_layer_stack.hpp>
#include <eng/field/tile_animation.hpp>
#include <eng/scene/virtual_scene.hpp>

namespace eng {

/// Nivel de contenido Tiled: bundle + capa base + cámara + consultas.
///
/// La capa base es la primera capa del bundle. Las capas adicionales se pueden
/// consultar con `layer(i)`/`find_layer(name)`; el render decide cómo
/// materializarlas. `objects` y `collision` son vistas no propietarias.
class Level {
public:
	using LayerView = eng::map::LayerView;
	using AssetView = eng::map::MapAssetView;

	constexpr Level() noexcept = default;

	/// Abre y valida un `MapBundle` v1, v2 o v3.
	/// \param bytes   bundle completo; debe sobrevivir al nivel.
	/// \param options geometría de cámara/viewport y política de wrap.
	/// \return `false` si el bundle es inválido o no tiene capas; ver `error()`.
	[[nodiscard]] bool open(eng::Span<const eng::u8> bytes,
				LevelOpenOptions options = {}) noexcept {
		m_asset = eng::map::MapAssetView {bytes};
		m_asset_bundle_size = bytes.size();
		m_error = LevelError::InvalidBundle;
		if (!m_asset.valid()) return false;
		if (m_asset.version() != eng::map::kMapBundleVersion &&
		    m_asset.version() != eng::map::kMapBundleVersionV2 &&
		    m_asset.version() != eng::map::kMapBundleVersionV3) {
			m_error = LevelError::UnsupportedVersion;
			return false;
		}
		if (m_asset.layer_count() == 0u) {
			m_error = LevelError::NoLayers;
			return false;
		}
		m_base = eng::map::LayerView {m_asset, 0u};
		if (!m_base.has_data() || m_base.width == 0u || m_base.height == 0u) {
			m_error = LevelError::InvalidGeometry;
			return false;
		}
		const u32 world_w = m_base.width * m_asset.tile_width();
		const u32 world_h = m_base.height * m_asset.tile_height();
		if (world_w == 0u || world_h == 0u || world_w > 0xffffu || world_h > 0xffffu) {
			m_error = LevelError::InvalidGeometry;
			return false;
		}
		const eng::Size2u viewport {options.viewport_w, options.viewport_h};
		const u16 world_w16 = world_w; const u16 world_h16 = world_h;
		if (options.camera_wrap_x || options.camera_wrap_y) {
			m_camera.reset_ring_axes(options.camera_wrap_x ? world_w16 : 0u,
				options.camera_wrap_y ? world_h16 : 0u,
				eng::scene::WorldRect {0u, 0u, world_w16, world_h16}, viewport);
		} else {
			m_camera.reset(eng::scene::WorldRect {0u, 0u, world_w16, world_h16},
				       viewport);
		}
		m_options = options;
		m_polygon_storage = options.polygon_storage;
		m_polygon_vertex_storage = options.polygon_vertices;
		const bool object_arena = !options.object_storage.empty() ||
			!options.object_image_storage.empty() ||
			!options.object_animation_storage.empty() ||
			!options.object_pair_storage.empty();
		if (object_arena && (options.object_storage.empty() ||
		    options.object_image_storage.empty() ||
		    options.object_animation_storage.empty() ||
		    options.object_pair_storage.empty())) {
			m_error = LevelError::InvalidOptions;
			return false;
		}
		m_object_storage = options.object_storage;
		m_object_image_storage = options.object_image_storage;
		m_object_animation_storage = options.object_animation_storage;
		m_object_pair_storage = options.object_pair_storage;
		const eng::Span<const eng::u8> animation_chunk = m_asset.animation_chunk();
		m_animation = eng::map::AnimationAssetView {animation_chunk};
		if (!animation_chunk.empty() && !m_animation.valid()) {
			m_error = LevelError::InvalidBundle;
			return false;
		}
		m_objects = {};
		m_logic_objects = {};
		const eng::Span<const eng::u8> gameplay_chunk = m_asset.gameplay_chunk();
		m_gameplay = eng::map::MapGameplayView {gameplay_chunk};
		if (!gameplay_chunk.empty() && !m_gameplay.valid()) {
			m_error = LevelError::InvalidBundle;
			return false;
		}
		// Copia los objetos lógicos de EGMP a la tabla fija; `bind_logic_objects` puede sustituirla.
		if (m_gameplay.valid()) {
			const u16 n = m_gameplay.logic_count();
			if (n > kLevelMaxLogicObjects) { m_error = LevelError::LogicObjectCapacity; return false; }
			for (u16 i = 0u; i < n; ++i) m_logic_storage[i] = m_gameplay.logic_object(i);
			if (n != 0u) m_logic_objects = eng::map::MapLogicObjectsView {eng::Span<const eng::map::MapLogicObjectView> {m_logic_storage.data(), n}};
		}
		m_collision = m_gameplay.valid()
			? eng::map::CollisionView {m_gameplay.collision()}
			: eng::map::CollisionView {};
		m_shape_grid.reset();
		m_shape_view = {};
		m_polygons = {};
		m_polygon_grid.reset();
		if (m_gameplay.valid() && m_gameplay.shape_count() <= kLevelMaxShapes) {
			for (u16 i = 0u; i < m_gameplay.shape_count(); ++i) {
				m_shape_storage[i] = m_gameplay.shape(i);
			}
			m_shape_view = eng::Span<const eng::map::CollisionShapeView> {
				m_shape_storage.data(), m_gameplay.shape_count()};
			m_shape_grid.build(m_shape_view);
		}
		if (!decode_polygon_table()) return false;
		if (!decode_object_table()) return false;
		m_layer_stack = {};
		m_animator = {};
		const u16 page_tiles = m_gameplay.valid() && m_gameplay.page_tiles() != 0u
			? m_gameplay.page_tiles()
			: eng::map::TilePageCache::kDefaultPageTiles;
		m_pages.configure(m_asset.tile_count(), page_tiles);
		m_error = LevelError::None;
		refresh_stats();
		return true;
	}

	/// `true` si el bundle está abierto y la capa base es válida.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return m_error == LevelError::None && m_base.has_data();
	}
	[[nodiscard]] constexpr LevelError error() const noexcept { return m_error; }
	/// Cierra y devuelve el nivel a su estado vacío.
	void close() noexcept { *this = Level {}; }

	/// Bundle validado del nivel (no propietario).
	[[nodiscard]] constexpr const eng::map::MapAssetView& asset() const noexcept {
		return m_asset;
	}
	/// `true` si el bundle v3 trae chunk `EGMP` de gameplay.
	[[nodiscard]] constexpr bool has_gameplay() const noexcept { return m_gameplay.valid(); }
	/// Vista de gameplay del bundle (vacía si no hay chunk v3).
	[[nodiscard]] constexpr const eng::map::MapGameplayView& gameplay() const noexcept {
		return m_gameplay;
	}
	/// Primera capa del bundle, la base por convención.
	[[nodiscard]] constexpr const eng::map::LayerView& base() const noexcept {
		return m_base;
	}
	/// Vista de una capa por índice; vacía si no existe.
	/// Devuelve la vista de una capa por índice.
	/// \param index índice de capa (0..layer_count-1).
	/// \return vista vacía si el índice no existe.
	/// Número de capas del bundle.
	[[nodiscard]] constexpr u16 layer_count() const noexcept { return m_asset.layer_count(); }
	/// Nombre estable de una capa v2/v3; vacío en v1 o fuera de rango.
	/// \param index índice de capa.
	/// \return bytes UTF-8 sin terminador.
	[[nodiscard]] constexpr eng::Span<const u8> layer_name(u16 index) const noexcept {
		return m_asset.layer_name(index);
	}
	[[nodiscard]] constexpr eng::map::LayerView layer(u16 index) const noexcept {
		return eng::map::LayerView {m_asset, index};
	}
	/// Tile físico de una celda en la capa `index`.
	/// \param index índice de capa.
	/// \param x celda X.
	/// \param y celda Y.
	/// \return tile de banco o centinela de vacío.
	[[nodiscard]] constexpr u16 tile_at(u16 index, s32 x, s32 y) const noexcept {
		return eng::map::LayerView {m_asset, index}.tile_at(x, y);
	}
	/// `VisualId` lógico de una celda.
	[[nodiscard]] constexpr u16 visual_id_at(u16 index, s32 x, s32 y) const noexcept {
		return eng::map::LayerView {m_asset, index}.visual_id_at(x, y);
	}
	/// Busca una capa por nombre estable (v2/v3). En v1 no hay nombres y devuelve
	/// `kInvalidMapLayer`.
	/// `kInvalidMapLayer`.
	/// \param name nombre UTF-8 sin terminador.
	/// \return índice de capa o `kInvalidMapLayer` en v1/si no existe.
	[[nodiscard]] eng::u16 find_layer(eng::util::StringView name) const noexcept {
		if (m_asset.version() != eng::map::kMapBundleVersionV2 &&
		    m_asset.version() != eng::map::kMapBundleVersionV3) return eng::map::kInvalidMapLayer;
		for (u16 i = 0u; i < m_asset.layer_count(); ++i) {
			const eng::Span<const eng::u8> layer_name = m_asset.layer_name(i);
			if (layer_name.size() != name.size()) continue;
			bool same = true;
			for (eng::usize j = 0u; j < layer_name.size(); ++j) {
				if (layer_name[j] != name[j]) { same = false; break; }
			}
			if (same) return i;
		}
		return eng::map::kInvalidMapLayer;
	}

	/// Páginas residentes del banco de tiles y pin lógico para el futuro
	/// `TilePageCache` con desalojo/streaming.
	[[nodiscard]] constexpr eng::map::TilePageCache& pages() noexcept { return m_pages; }
	[[nodiscard]] constexpr const eng::map::TilePageCache& pages() const noexcept { return m_pages; }
	/// Incrementa el pin de una página residente.
	/// \param page índice de página.
	/// \return `false` si la página no existe.
	[[nodiscard]] constexpr bool pin_page(eng::u16 page) noexcept { return m_pages.pin(page); }
	/// Decrementa el pin de una página.
	/// \param page índice de página; fuera de rango no hace nada.
	void unpin_page(eng::u16 page) noexcept { m_pages.unpin(page); }

	/// Cámara mutable del nivel (mundo en píxeles).
	[[nodiscard]] constexpr eng::scene::Camera2D& camera() noexcept { return m_camera; }
	/// Cámara de solo lectura.
	[[nodiscard]] constexpr const eng::scene::Camera2D& camera() const noexcept {
		return m_camera;
	}
	/// Tablas de animación opcionales del bundle (no propietarias).
	[[nodiscard]] constexpr bool has_animations() const noexcept { return m_animation.valid(); }
	[[nodiscard]] constexpr const eng::map::AnimationAssetView& animation() const noexcept {
		return m_animation;
	}
	/// Configura un `TileAnimator` desde el chunk de animación del bundle y lo
	/// liga al nivel. Los bancos de frames/máscaras son DMA Chip y los aporta el
	/// llamador; el bundle solo contiene las tablas BE.
	/// \param animator animador a configurar; debe sobrevivir al nivel.
	/// \param sheet banco planar de frames en Chip.
	/// \param masks banco de máscaras en Chip.
	/// \return `false` si el bundle no trae animaciones o el animador rechaza
	///         las tablas/geometría.
	bool configure_animator(eng::playfield::TileAnimator& animator,
				eng::ChipView<eng::PatternTag> sheet,
				eng::ChipView<eng::MaskTag> masks) noexcept {
		if (!m_animation.valid() || !animator.configure_asset(m_animation, sheet, masks)) return false;
		bind_animator(animator);
		refresh_stats();
		return true;
	}

	/// Liga el animador externo de capas vivas (no propietario).
	/// \param animator animador configurado; debe sobrevivir al nivel.
	void bind_animator(const eng::playfield::TileAnimator& animator) noexcept {
		m_animator = animator;
	}
	[[nodiscard]] constexpr bool has_animator() const noexcept { return m_animator.valid(); }
	[[nodiscard]] constexpr eng::Ref<const eng::playfield::TileAnimator> animator() const noexcept {
		return m_animator;
	}


	/// Liga la tabla de objetos de runtime (no propietaria).
	/// \param objects vista no propietaria que debe sobrevivir al nivel.
	void bind_objects(const eng::map::MapObjectsView& objects) noexcept {
		m_objects = objects;
		m_objects_from_bundle = false;
		if (m_error == LevelError::None) refresh_stats();
	}
	[[nodiscard]] constexpr bool has_objects() const noexcept {
		return m_objects.valid() && m_objects.count() != 0u;
	}
	[[nodiscard]] constexpr const eng::map::MapObjectsView& objects() const noexcept {
		return m_objects;
	}
	/// Offset en palabras de la tabla de pares interleaved de `image`.
	/// Solo válido para tablas decodificadas del bundle; 0 si es externa.
	[[nodiscard]] constexpr u32 object_pair_word_offset(u16 image) const noexcept {
		if (image >= m_object_pair_storage.size()) return 0u;
		return m_object_pair_storage[image];
	}
	/// Liga los bancos DMA externos usados por el nivel.
	/// \param assets vistas no propietarias; deben sobrevivir al nivel.
	void bind_assets(const eng::map::LevelAssets& assets) noexcept { m_assets = assets; }
	[[nodiscard]] constexpr const eng::map::LevelAssets& assets() const noexcept {
		return m_assets;
	}
	/// Construye un `Sprite` por imagen de objeto a partir de `assets().object_pair`
	/// y de los metadatos `EOBJ` del bundle.
	/// \param out destino con capacidad al menos `objects().image_count()`.
	/// \return `true` si todas las imágenes caben y sus offsets son válidos.
	[[nodiscard]] bool build_object_sprites(eng::Span<eng::graphics::Sprite> out) const noexcept {
		const eng::map::MapObjectsView& objects = m_objects;
		if (m_assets.object_planes > 6u || !m_objects_from_bundle || !objects.valid() ||
		    out.size() < objects.image_count() ||
		    (!m_assets.has_object_pair() && !m_assets.has_object_sheet())) return false;
		for (u16 i = 0u; i < objects.image_count(); ++i) {
			const eng::map::MapObjectImageView& image = objects.image(i);
			if (image.width == 0u || image.height == 0u || (image.width % 16u) != 0u) {
				return false;
			}
			if (m_assets.has_object_pair()) {
				const eng::u32 offset = m_object_pair_storage[i] * 2u;
				const eng::u32 bytes = eng::u32(image.height) * m_assets.object_planes *
					eng::u32(4u * (image.width / 16u)) * 2u;
				if (bytes == 0u || offset > m_assets.object_pair.size() ||
				    bytes > m_assets.object_pair.size() - offset) return false;
				eng::graphics::Bob bob {};
				bob.sheet = m_assets.object_pair.subview(offset, bytes);
				bob.width = image.width;
				bob.width *= 2u;
				bob.height = image.height;
				bob.planes = m_assets.object_planes;
				bob.frame_count = 1u;
				bob.layout = eng::graphics::BobLayout::Interleaved;
				bob.draw = eng::graphics::BobDraw::CookieCut;
				bob.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
				out[i] = eng::graphics::Sprite {bob, bytes, 0u};
			} else {
				eng::map::MapObjectAnimationView animation {};
				if (objects.animation_count() != 0u) {
					bool found = false;
					for (u16 object = 0u; object < objects.count(); ++object) {
						if (objects.object(object).image != i) continue;
						animation = objects.animation(object);
						found = true;
						break;
					}
					if (!found) {
						animation.frame_count = 1u;
						animation.frame_stride_words = image.row_words * image.height;
					}
				} else {
					animation.frame_count = 1u;
					animation.frame_stride_words = image.row_words * image.height;
				}
				out[i] = eng::map::map_object_sprite(image, animation, m_assets.object_planes,
								      m_assets.object_sheet, m_assets.object_masks);
				if (!out[i].valid()) return false;
			}
		}
		return true;
	}
	/// Construye el sprite de un objeto concreto; usa su propia animación.
	/// \param object_index índice en `objects()`.
	/// \param out sprite de salida.
	/// \return `false` si el objeto, la imagen o los offsets no son válidos.
	[[nodiscard]] bool build_object_sprite(u16 object_index, eng::graphics::Sprite& out) const noexcept {
		const eng::map::MapObjectsView& objects = m_objects;
		if (m_assets.object_planes > 6u || !m_objects_from_bundle || !objects.valid() ||
		    object_index >= objects.count() ||
		    (!m_assets.has_object_pair() && !m_assets.has_object_sheet())) return false;
		const eng::map::MapObjectView& object = objects.object(object_index);
		const eng::map::MapObjectImageView& image = objects.image_of(object);
		if (image.width == 0u || image.height == 0u || (image.width % 16u) != 0u) return false;
		if (m_assets.has_object_pair()) {
			const eng::u32 offset = m_object_pair_storage[object.image] * 2u;
			const eng::u32 bytes = eng::u32(image.height) * m_assets.object_planes *
				eng::u32(4u * (image.width / 16u)) * 2u;
			if (bytes == 0u || offset > m_assets.object_pair.size() ||
			    bytes > m_assets.object_pair.size() - offset) return false;
			eng::graphics::Bob bob {};
			bob.sheet = m_assets.object_pair.subview(offset, bytes);
			bob.width = image.width;
			bob.width *= 2u;
			bob.height = image.height;
			bob.planes = m_assets.object_planes;
			bob.frame_count = 1u;
			bob.layout = eng::graphics::BobLayout::Interleaved;
			bob.draw = eng::graphics::BobDraw::CookieCut;
			bob.mask_pack = eng::graphics::BobMaskPack::InterleavedPair;
			out = eng::graphics::Sprite {bob, bytes, 0u};
			return out.valid();
		}
		eng::map::MapObjectAnimationView animation {};
		if (objects.animation_count() != 0u) {
			animation = objects.animation(object_index);
		} else {
			animation.frame_count = 1u;
			animation.frame_stride_words = image.row_words * image.height;
		}
		out = eng::map::map_object_sprite(image, animation, m_assets.object_planes,
						      m_assets.object_sheet, m_assets.object_masks);
		return out.valid();
	}
	/// Liga objetos lógicos tipados (spawn/trigger/collider/...).
	/// \param objects vista no propietaria que debe sobrevivir al nivel.
	void bind_logic_objects(const eng::map::MapLogicObjectsView& objects) noexcept {
		m_logic_objects = objects;
		if (m_error == LevelError::None) refresh_stats();
	}
	[[nodiscard]] constexpr const eng::map::MapLogicObjectsView& logic_objects() const noexcept {
		return m_logic_objects;
	}

	/// Configura la pila de capas vivas (`Base`/`Overlay`/`Occluder`). El nivel
	/// conserva solo las bindings (deben sobrevivir al nivel); el `XlimitedScene`
	/// las usa para componer y para el pase `after_actors` con su `TileAnimator`.
	/// Configura la pila de capas vivas.
	/// \param layers bindings no propietarias; deben sobrevivir al nivel.
	/// \param baked_through índice de la última capa horneada; `0xff` = ninguna.
	void configure_layers(eng::Span<const eng::playfield::TileLayerBinding> layers,
			      eng::u8 baked_through = 0xffu) noexcept {
		m_layer_stack.configure(layers, baked_through);
	}
	/// Bindings vivos del `TileAnimator`: `AnimatedOverlay` con prioridad fondo/decor/foreground; las capas de `occluder_mask` (bit `i` = capa `i`) pasan a `Occluder` y se pintan en `after_actors`.
	/// \param animator animador configurado; \param cover_layer capa excluida o `0xff`; \param occluder_mask capas `Occluder` (0 = todas overlay). \return `false` sin capas vivas o animador no listo; metadatos Tiled/parallax automáticos siguen pendientes.
	[[nodiscard]] bool configure_layers_from_animator(const eng::playfield::TileAnimator& animator, eng::u8 cover_layer = 0xffu, eng::u32 occluder_mask = 0u) noexcept {
		if (!animator.configured()) return false;
		const eng::u16 count = animator.layer_count();
		if (count == 0u || count > eng::playfield::kTileAnimationMaxLayers) return false;
		eng::u8 n = 0u;
		for (eng::u8 layer = 0u; layer < count; ++layer) {
			if (layer == cover_layer) continue;
			const bool occ = (occluder_mask & (1u << layer)) != 0u;
			const auto mode = occ ? eng::playfield::TileLayerMode::Occluder : eng::playfield::TileLayerMode::AnimatedOverlay;
			const auto pr = occ ? eng::playfield::kTileLayerPriorityForeground : (layer == 0u ? eng::playfield::kTileLayerPriorityBackground : (layer + 1u == count ? eng::playfield::kTileLayerPriorityForeground : eng::playfield::kTileLayerPriorityDecor));
			m_auto_layer_bindings[n++] = eng::playfield::TileLayerBinding {layer, mode, false, pr};
		}
		if (n == 0u) return false;
		m_layer_stack.configure(eng::Span<const eng::playfield::TileLayerBinding> {m_auto_layer_bindings.data(), n});
		return true;
	}
	[[nodiscard]] constexpr const eng::playfield::TileLayerStack& layer_stack() const noexcept {
		return m_layer_stack;
	}
	[[nodiscard]] constexpr bool has_occluders() const noexcept {
		return m_layer_stack.has_occluders();
	}
	[[nodiscard]] constexpr eng::u16 live_layer_count() const noexcept {
		return m_layer_stack.live_count();
	}
	/// Ejecuta la pasada inicial de capas vivas sobre la escena/presenter
	/// (p. ej. `XlimitedScene`) con el save-under del llamador.
	/// \tparam Backend backend del presenter.
	/// \tparam Scene presenter con `draw_animation_stack(Backend&, FramePlan&, const TileLayerStack&, Saver&)`.
	/// \tparam Saver cache de save-under por celda.
	/// \param backend backend ya inicializado.
	/// \param scene presenter ya configurado.
	/// \param plan plan de frame reutilizable.
	/// \param saver cache de save-under por celda (puede ser el no-op del presenter).
	/// \return `false` si el presenter rechaza un trabajo.
	template <class Backend, class Scene, class Saver>
	bool present_live_layers(Backend& backend, Scene& scene,
				 eng::graphics::FramePlan& plan, Saver& saver) const {
		return scene.draw_animation_stack(backend, plan, m_layer_stack, saver);
	}
	/// Pase `after_actors`: redibuja solo los occluders de la pila del nivel que
	/// intersectan las zonas sucias. El presenter sigue siendo responsable de
	/// ejecutar el plan y de ordenar actores antes/después.
	/// \tparam Scene presenter con `draw_animation_occluders`.
	/// \tparam Backend backend concreto del presenter.
	/// \param scene presenter configurado.
	/// \param backend backend ya inicializado.
	/// \param plan plan de frame reutilizable.
	/// \param dirty zonas sucias en coordenadas de pantalla.
	/// \return `false` si el presenter rechaza un trabajo.
	template <class Scene, class Backend>
	bool after_actors(Scene& scene, Backend& backend, eng::graphics::FramePlan& plan,
			  eng::Span<const eng::graphics::DirtyRect> dirty) const {
		return scene.draw_animation_occluders(backend, plan, m_layer_stack, dirty);
	}

	/// Liga la máscara de colisión por celda (no propietaria).
	/// \param collision vista no propietaria que debe sobrevivir al nivel.
	void bind_collision(const eng::map::TileCollisionView& collision) noexcept {
		m_collision = eng::map::CollisionView {collision};
		m_shape_grid.reset();
		if (m_error == LevelError::None) refresh_stats();
	}
	/// Liga formas rectangulares de colisión (objetos/puertas) sobre la máscara.
	/// Liga formas rectangulares de colisión.
	/// \param shapes vista no propietaria que debe sobrevivir al nivel.
	void bind_shapes(eng::Span<const eng::map::CollisionShapeView> shapes) noexcept {
		m_collision = eng::map::CollisionView {m_collision.tiles(), shapes};
		m_shape_view = shapes;
		m_shape_grid.build(shapes);
	}
	/// Liga colliders poligonales externos (no propietarios).
	/// \param polygons pares `(x,y)` en píxeles de mundo; deben sobrevivir al nivel.
	void bind_polygons(eng::Span<const eng::map::CollisionPolygonView> polygons) noexcept {
		m_polygons = polygons;
		m_polygon_grid.build(polygons);
		m_stats.polygons = static_cast<u16>(polygons.size());
	}
	/// Consulta de gameplay por celda; no mira el tile visual.
	/// Consulta de solidez por celda.
	/// \param x celda X (puede ser negativa si el mapa envuelve).
	/// \param y celda Y (puede ser negativa si el mapa envuelve).
	/// \return `true` si la celda o una shape en coordenadas de mundo es sólida.
	[[nodiscard]] constexpr bool solid_at(eng::s32 x, eng::s32 y) const noexcept {
		return m_collision.solid_at(x, y);
	}
	/// Material de la celda de colisión (0 = libre).
	/// \param x celda X.
	/// \param y celda Y.
	/// \return byte de material o 0.
	[[nodiscard]] constexpr u8 material_at(s32 x, s32 y) const noexcept {
		return m_collision.tiles().value_at(x, y);
	}
	/// Consulta de celda explícita; equivalente a `solid_at(x,y)`.
	[[nodiscard]] constexpr bool cell_solid_at(eng::s32 x, eng::s32 y) const noexcept {
		return solid_at(x, y);
	}
	[[nodiscard]] bool solid_at(eng::s32 x, eng::s32 y, eng::s32 world_x,
				    eng::s32 world_y) const noexcept {
		if (m_collision.solid_at(x, y, world_x, world_y)) return true;
		return shape_solid_at(world_x, world_y) || polygon_solid_at(world_x, world_y);
	}
	/// Consulta de mundo: celda bajo el punto más shapes y polígonos.
	[[nodiscard]] bool solid_at_world(eng::s32 world_x, eng::s32 world_y) const noexcept {
		const s32 tw = m_asset.valid() && m_asset.tile_width() != 0u ? m_asset.tile_width() : 16;
		const s32 th = m_asset.valid() && m_asset.tile_height() != 0u ? m_asset.tile_height() : 16;
		return m_collision.solid_at(world_x / tw, world_y / th, world_x, world_y) ||
		       shape_solid_at(world_x, world_y) || polygon_solid_at(world_x, world_y);
	}
	[[nodiscard]] constexpr const eng::map::CollisionView& collision() const noexcept {
		return m_collision;
	}
	/// Consulta si un rectángulo de mundo está libre para un actor. Muestrea
	/// esquinas y puntos intermedios cada `step` píxeles (16 por defecto) contra
	/// celdas + shapes; no resuelve deslizamiento ni penetración, solo decide si
	/// la posición candidata es válida.
	/// \param x borde izquierdo en píxeles de mundo.
	/// \param y borde superior en píxeles de mundo.
	/// \param w ancho del actor en píxeles (>0).
	/// \param h alto del actor en píxeles (>0).
	/// \param step separación de muestras en píxeles (>0).
	/// \return `true` si no hay colisión ligada o si todas las muestras están libres.
	[[nodiscard]] bool rect_free(s32 x, s32 y, u16 w, u16 h, u16 step = 16u) const noexcept {
		if (w == 0u || h == 0u ||
		    (!m_collision.tiles().valid() && m_collision.shapes().empty() &&
		     (!m_gameplay.valid() || m_gameplay.shape_count() == 0u) &&
		     m_polygons.empty())) return true;
		if (step == 0u) step = 16u;
		const s32 tile_w = m_asset.valid() && m_asset.tile_width() != 0u ? m_asset.tile_width() : 16u;
		const s32 tile_h = m_asset.valid() && m_asset.tile_height() != 0u ? m_asset.tile_height() : 16u;
		const s32 right = x + w - 1;
		const s32 bottom = y + h - 1;
		for (s32 py = y; py <= bottom; py += step) {
			const s32 sample_y = py < bottom && py + step > bottom ? bottom : py;
			for (s32 px = x; px <= right; px += step) {
				const s32 sample_x = px < right && px + step > right ? right : px;
				if (m_collision.solid_at(sample_x / tile_w, sample_y / tile_h, sample_x, sample_y) ||
				    shape_solid_at(sample_x, sample_y) ||
				    polygon_solid_at(sample_x, sample_y)) return false;
			}
		}
		return true;
	}

	/// Comprueba un desplazamiento recto muestreando posiciones intermedias.
	/// \param from_x origen X en píxeles de mundo.
	/// \param from_y origen Y en píxeles de mundo.
	/// \param to_x destino X en píxeles de mundo.
	/// \param to_y destino Y en píxeles de mundo.
	/// \param w ancho del actor.
	/// \param h alto del actor.
	/// \param sample separación de muestras en píxeles (0 = 4).
	/// \return `false` si alguna posición intermedia no está libre.
	[[nodiscard]] bool sweep_free(s32 from_x, s32 from_y, s32 to_x, s32 to_y,
				      u16 w, u16 h, u16 sample = 4u) const noexcept {
		if (sample == 0u) sample = 4u;
		const s32 dx = to_x - from_x;
		const s32 dy = to_y - from_y;
		const s32 adx = dx < 0 ? -dx : dx;
		const s32 ady = dy < 0 ? -dy : dy;
		const s32 distance = adx > ady ? adx : ady;
		const s32 steps = distance / sample + 1;
		for (s32 i = 0; i <= steps; ++i) {
			const s32 x = from_x + (dx * i) / steps;
			const s32 y = from_y + (dy * i) / steps;
			if (!rect_free(x, y, w, h, sample)) return false;
		}
		return true;
	}
	/// Desplaza un rectángulo con deslizamiento por ejes.
	/// Prueba X y después Y por separado; si un eje se bloquea, conserva esa
	/// coordenada y permite avanzar por el otro. No resuelve penetración.
	/// \param x borde izquierdo mutable en píxeles de mundo.
	/// \param y borde superior mutable en píxeles de mundo.
	/// \param dx desplazamiento X.
	/// \param dy desplazamiento Y.
	/// \param w ancho del actor.
	/// \param h alto del actor.
	/// \param step muestreo de `sweep_free`.
	/// \return `true` si se movió al menos un eje.
	[[nodiscard]] bool move_rect(s32& x, s32& y, s16 dx, s16 dy,
				    u16 w, u16 h, u16 step = 16u) const noexcept {
		if (w == 0u || h == 0u) return false;
		const s32 target_x = x + dx;
		const s32 target_y = y + dy;
		bool moved = false;
		if (dx != 0 && sweep_free(x, y, target_x, y, w, h, step)) {
			x = target_x;
			moved = true;
		}
		if (dy != 0 && sweep_free(x, y, x, target_y, w, h, step)) {
			y = target_y;
			moved = true;
		}
		return moved;
	}
	/// Liga la máscara de sombra usada por la presentación para telemetría.
	/// No la aplica ni la posee; el llamador conserva la memoria Chip.
	/// \param mask máscara keep 1bpp que debe sobrevivir al nivel.
	/// \param src_x recorte X aplicado por el presenter.
	/// \param src_y recorte Y aplicado por el presenter.
	/// \param route vía usada (`Cpu`/`Blitter`); `None` desactiva la telemetría.
	void bind_shadow(const eng::map::ShadowMaskView& mask, s16 src_x, s16 src_y,
			 eng::map::ShadowMaskRoute route) noexcept {
		m_shadow = mask;
		m_shadow_x = src_x;
		m_shadow_y = src_y;
		m_shadow_route = route;
		refresh_shadow_stats();
	}
	/// Vista de la máscara de sombra ligada (no propietaria).
	[[nodiscard]] constexpr const eng::map::ShadowMaskView& shadow() const noexcept {
		return m_shadow;
	}
	/// Construye la vista de sombra desde los metadatos `EGMP` v2 y el banco
	/// `LevelAssets::shadow`. No la liga ni la aplica.
	[[nodiscard]] constexpr eng::map::ShadowMaskView make_shadow_mask() const noexcept {
		eng::map::ShadowMaskView out {};
		out.bytes = m_assets.shadow;
		out.width = m_gameplay.valid() ? m_gameplay.shadow_width() : 0u;
		out.height = m_gameplay.valid() ? m_gameplay.shadow_height() : 0u;
		out.row_bytes = m_gameplay.valid() ? m_gameplay.shadow_row_bytes() : 0u;
		return out;
	}

	[[nodiscard]] constexpr const LevelStats& stats() const noexcept { return m_stats; }
	/// Opciones de apertura usadas por `open`.
	[[nodiscard]] constexpr const LevelOpenOptions& options() const noexcept {
		return m_options;
	}

private:
	[[nodiscard]] bool polygon_solid_at(s32 x, s32 y) const noexcept {
		if (m_polygons.empty()) return false;
		if (m_polygon_grid.ready()) return m_polygon_grid.solid_at(m_polygons, x, y);
		for (const eng::map::CollisionPolygonView polygon : m_polygons) {
			if (polygon.valid() && eng::map::PolygonGrid::point_inside(polygon, x, y)) return true;
		}
		return false;
	}

	[[nodiscard]] bool shape_solid_at(s32 x, s32 y) const noexcept {
		if (!m_shape_view.empty()) {
			if (m_shape_grid.ready()) return m_shape_grid.solid_at(m_shape_view, x, y);
			for (const eng::map::CollisionShapeView shape : m_shape_view) {
				if (shape.material != 0u && x >= shape.x &&
				    x < s32(shape.x) + s32(shape.w) && y >= shape.y &&
				    y < s32(shape.y) + s32(shape.h)) return true;
			}
			return false;
		}
		return m_gameplay.valid() && m_gameplay.shape_solid_at(x, y);
	}


	/// Decodifica el chunk `EPOL` opcional en almacenamiento fijo.
	[[nodiscard]] bool decode_polygon_table() noexcept {
		m_polygons = {};
		m_polygon_grid.reset();
		const eng::Span<const eng::u8> chunk = m_gameplay.valid()
			? m_gameplay.polygon_chunk()
			: eng::Span<const eng::u8> {};
		if (chunk.empty()) return true;
		const eng::map::MapPolygonTableView table {chunk};
		if (!table.valid()) {
			m_error = LevelError::InvalidBundle;
			return false;
		}
		if (table.polygon_count() > m_polygon_storage.size() ||
		    table.vertex_count() > m_polygon_vertex_storage.size()) {
			m_error = LevelError::PolygonCapacity;
			return false;
		}
		u16 vertex = 0u;
		for (u16 i = 0u; i < table.polygon_count(); ++i) {
			const u16 source_offset = table.polygon_vertex_offset(i);
			const u16 count = table.polygon_vertex_count(i);
			for (u16 p = 0u; p < count; ++p) {
				m_polygon_vertex_storage[vertex + p] = table.vertex(source_offset + p);
			}
			m_polygon_storage[i].points = eng::Span<const s16> {
				m_polygon_vertex_storage.data() + vertex, count};
			m_polygon_storage[i].material = table.polygon(i).material;
			m_polygon_storage[i].reserved = 0u;
			vertex = static_cast<u16>(vertex + count);
		}
		m_polygons = eng::Span<const eng::map::CollisionPolygonView> {
			m_polygon_storage.data(), table.polygon_count()};
		m_polygon_grid.build(m_polygons);
		return true;
	}

	/// \return `false` si el chunk es incoherente o excede la capacidad.
	[[nodiscard]] bool decode_object_table() noexcept {
		m_objects = {};
		m_objects_from_bundle = false;
		const eng::Span<const eng::u8> chunk = m_gameplay.valid()
			? m_gameplay.object_chunk()
			: eng::Span<const eng::u8> {};
		if (chunk.empty()) return true;
		const eng::map::MapObjectTableView table {chunk};
		if (!table.valid()) {
			m_error = LevelError::InvalidBundle;
			return false;
		}
		if (table.object_count() > m_object_storage.size() ||
		    table.image_count() > m_object_image_storage.size() ||
		    table.image_count() > m_object_pair_storage.size() ||
		    table.animation_count() > m_object_animation_storage.size()) {
			m_error = LevelError::ObjectCapacity;
			return false;
		}
		for (u16 i = 0u; i < table.object_count(); ++i) m_object_storage[i] = table.object(i);
		for (u16 i = 0u; i < table.image_count(); ++i) {
			m_object_image_storage[i] = table.image(i);
			m_object_pair_storage[i] = table.pair_word_offset(i);
		}
		for (u16 i = 0u; i < table.animation_count(); ++i) {
			m_object_animation_storage[i] = table.animation(i);
		}
		if (table.animation_count() != 0u && table.animation_count() != table.object_count()) {
			m_error = LevelError::InvalidBundle;
			return false;
		}
		m_objects = eng::map::MapObjectsView {
			eng::Span<const eng::map::MapObjectView> {m_object_storage.data(),
				table.object_count()},
			eng::Span<const eng::map::MapObjectImageView> {m_object_image_storage.data(),
				table.image_count()},
			table.foreground_count(),
			table.animation_count() == 0u
				? eng::Span<const eng::map::MapObjectAnimationView> {}
				: eng::Span<const eng::map::MapObjectAnimationView> {
					m_object_animation_storage.data(), table.animation_count()},
		};
		if (!m_objects.valid()) {
			m_objects = {};
			m_error = LevelError::InvalidBundle;
			return false;
		}
		m_objects_from_bundle = true;
		return true;
	}

	/// Recalcula `LevelStats` a partir de las vistas ligadas.
	void refresh_stats() noexcept {
		m_stats.layers = m_asset.layer_count();
		m_stats.tiles = m_asset.tile_count();
		m_stats.visual_ids = m_asset.visual_count();
		m_stats.palette_colors = m_asset.palette_count();
		m_stats.planes = m_asset.planes();
		m_stats.bundle_bytes = m_asset_bundle_size;
		m_stats.objects = m_objects.valid() ? m_objects.count() : 0u;
		m_stats.logic_objects = m_logic_objects.valid() ? m_logic_objects.count() :
			(m_gameplay.valid() ? m_gameplay.logic_count() : 0u);
		m_stats.animation_groups = m_animation.valid() ? m_animation.group_count() : 0u;
		m_stats.animation_layers = m_animation.valid() ? m_animation.layer_count() : 0u;
		m_stats.collision_width = m_collision.width();
		m_stats.collision_height = m_collision.height();
		m_stats.gameplay_bytes = m_gameplay.valid() ? u32(m_asset.gameplay_chunk().size()) : 0u;
		m_stats.gameplay_shapes = m_gameplay.valid() ? m_gameplay.shape_count() : 0u;
		m_stats.polygons = m_polygons.size();
		refresh_shadow_stats();
	}

	/// Refresca solo los campos de la máscara de sombra; es válido antes de
	/// `open` para que el HUD pueda leerla sin depender del bundle.
	void refresh_shadow_stats() noexcept {
		const bool active = m_shadow.valid() && m_shadow_route != eng::map::ShadowMaskRoute::None;
		m_stats.shadow_width = active ? m_shadow.width : 0u;
		m_stats.shadow_height = active ? m_shadow.height : 0u;
		m_stats.shadow_bytes = active ? u32(m_shadow.stride()) * m_shadow.height : 0u;
		m_stats.shadow_x = active ? m_shadow_x : 0;
		m_stats.shadow_y = active ? m_shadow_y : 0;
		m_stats.shadow_route = active ? m_shadow_route : eng::map::ShadowMaskRoute::None;
	}

	/// `MapAssetView` no expone el tamaño del span original; se conserva aparte
	/// para telemetría sin obligar a un puntero extra en el consumidor.
	[[nodiscard]] constexpr eng::usize m_asset_bytes_size() const noexcept {
		return m_asset_bundle_size;
	}

	eng::map::MapAssetView m_asset {};
	eng::map::MapGameplayView m_gameplay {};
	eng::map::LayerView m_base {};
	eng::map::AnimationAssetView m_animation {};
	eng::map::LevelAssets m_assets {};
	eng::map::MapObjectsView m_objects {};
	bool m_objects_from_bundle = false;
	eng::Span<eng::map::MapObjectView> m_object_storage {};
	eng::Span<eng::map::MapObjectImageView> m_object_image_storage {};
	eng::Span<eng::map::MapObjectAnimationView> m_object_animation_storage {};
	eng::Span<eng::u32> m_object_pair_storage {};
	eng::map::MapLogicObjectsView m_logic_objects {};
	eng::util::Array<eng::map::MapLogicObjectView, kLevelMaxLogicObjects> m_logic_storage {};
	eng::map::CollisionView m_collision {};
	eng::util::Array<eng::map::CollisionShapeView, kLevelMaxShapes> m_shape_storage {};
	eng::Span<const eng::map::CollisionShapeView> m_shape_view {};
	eng::map::ShapeGrid m_shape_grid {};
	eng::Span<const eng::map::CollisionPolygonView> m_polygons {};
	eng::Span<eng::map::CollisionPolygonView> m_polygon_storage {};
	eng::Span<s16> m_polygon_vertex_storage {};
	eng::map::PolygonGrid m_polygon_grid {};
	eng::playfield::TileLayerStack m_layer_stack {};
	eng::util::Array<eng::playfield::TileLayerBinding,
			 eng::playfield::kTileAnimationMaxLayers> m_auto_layer_bindings {};
	eng::map::TilePageCache m_pages {};
	eng::Ref<const eng::playfield::TileAnimator> m_animator {}; ///< animador externo opcional.
	eng::scene::Camera2D m_camera {};
	eng::map::ShadowMaskView m_shadow {};
	s16 m_shadow_x = 0;
	s16 m_shadow_y = 0;
	eng::map::ShadowMaskRoute m_shadow_route = eng::map::ShadowMaskRoute::None;
	LevelOpenOptions m_options {};
	LevelStats m_stats {};
	LevelError m_error = LevelError::InvalidBundle;
	eng::usize m_asset_bundle_size = 0u; ///< bytes del span abierto; para stats.
};

} // namespace eng
