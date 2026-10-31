// Demo 209: Beginning Fields a 3 planos (8 colores) con cámara de splines,
// flores animadas por paleta y fuego por frames. Es la variante de bajo coste de la 120: el
// mundo está pre-dibujado en un bitmap flat y el scroll SOLO mueve punteros
// (BPLxPT/BPLCON1); no hay blits por frame.
//
// Assets: `out/assets/tiled/beginning-fields-3bpp/` (png2amiga con
// `--mode lores --depth 3 --dither floyd-steinberg` sobre el composed.png de
// Beginning Fields; mapa planar + paleta de 8 colores). Las flores usan el
// índice 6 y se ciclan por Copper; la llama usa el 7 y añade cuatro frames.
//
//   bash tools/build/build-demo.sh demos/techniques/amiga/playfield/209_tiled_beginning_fields_3bpp --release
//   bash tools/run/run-demo.sh demos/techniques/amiga/playfield/209_tiled_beginning_fields_3bpp

#include <eng/api/api.hpp>
#include <eng/core/util/text_line.hpp>
#include <eng/debug/host_hud.hpp>
#include <eng/debug/prof.hpp>
#include <eng/debug/run_status.hpp>
#include <eng/debug/version.hpp>
#include <eng/field/flat_playfield.hpp>
#include <eng/field/xlimited.hpp>
#include <eng/platform/amiga/backend.hpp>
#include <eng/platform/amiga/entry.hpp>
#include <eng/scene/arc_path.hpp>

#include "../../../../../../out/assets/tiled/beginning-fields-3bpp/world_3bpp.h"

// Mundo planar interleaved `[fila][plano][80 B]` (640x640x3). Se carga en Chip
// y se copia al bitmap del playfield en `init`; después no se vuelve a tocar.
__asm__(".section world3.MEMF_CHIP, \"aw\"\n"
	".globl g_world3\ng_world3:\n"
	".align 2\n"
	".incbin \"out/assets/tiled/beginning-fields-3bpp/world_3bpp.bin\"\n"
	".globl g_world3_size\ng_world3_size:\n"
	".long . - g_world3");
extern "C" const unsigned char g_world3[];
extern "C" const unsigned int g_world3_size;

namespace {

namespace playfield = eng::playfield;

constexpr eng::u16 kWorldW = 640u;
constexpr eng::u16 kWorldH = 640u;
constexpr eng::u16 kViewW = 320u;
constexpr eng::u16 kViewH = 256u;
constexpr eng::u8 kPlanes = 3u;
constexpr eng::u16 kFetchBytes = 42u;
constexpr eng::debug::Version kVersion {1u, 0u};
constexpr eng::u32 kReadyDetail = 0x20900000u;
#if defined(DEMO_TURBO)
constexpr eng::s32 kScrollPxPerFrame = 16; // modo turbo explícito (build)
#else
constexpr eng::s32 kScrollPxPerFrame = 6;  // visita normal: 6 px/frame constantes
#endif
constexpr eng::u16 kStopEveryFrames = 110u; // ~2,2 s de recorrido entre paradas
constexpr eng::u16 kStopFrames = 80u;       // ~1,6 s de parada para ver flores
constexpr eng::u16 kFireWorldX = 16u * 16u; // origen de la celda del fuego
constexpr eng::u16 kFireWorldY = 29u * 16u;
constexpr eng::u16 kFireTileW = 32u; // cubre la silueta aunque cruce dos celdas
constexpr eng::u16 kFireTileH = 16u;
constexpr eng::u16 kFirePlaneWords = kFireTileW * kFireTileH / 16u; // 32 palabras por plano


// Paleta viva: 0..5 del mapa; 6 = flores, 7 = fuego. Solo hay 8 colores, así
// que los índices reservados se eligen **dentro de la gama del mapa**: crema
// tostada para las flores y ocre/marrón para la llama. Evitamos amarillos o
// rosas saturados que chirríen con el resto de la escena.
constexpr eng::u16 kFlowerCycle[4] = {0x0fea, 0x0eda, 0x0fda, 0x0eca};
constexpr eng::u16 kFireCycle[4] = {0x0f00, 0x0f40, 0x0f80, 0x0fc0}; // rojo -> naranja -> amarillo



/// Catmull-Rom en **16.8**: `p*` y el retorno son Q8 (px<<8), `t` es Q8 (0..256).
/// Los productos intermedios caben en 32 bits (sin `__mulsi3`/heap; es una
/// llamada por frame, no por píxel). El compositor convierte a píxel entero.
constexpr eng::s32 catmull_q8(eng::s32 p0, eng::s32 p1, eng::s32 p2, eng::s32 p3,
			      eng::s32 t) {
	const eng::s32 t2 = (t * t) >> 8;
	const eng::s32 t3 = (t2 * t) >> 8;
	const eng::s32 v = 2 * p1 * 256 + (-p0 + p2) * t +
			   (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
			   (-p0 + 3 * p1 - 3 * p2 + p3) * t3;
	return v / 512;
}

/// Punto de la cámara (esquina superior izquierda del viewport) dentro de los
/// límites del mundo. `x` mínimo 1: el mapper flat reserva una palabra antes del
/// borde izquierdo (ver `map_flat_scroll`).
struct CameraPoint {
	eng::s16 x;
	eng::s16 y;
};

constexpr CameraPoint kTour[] = {
	{16, 0}, {320, 0}, {16, 120}, {320, 240},
	{16, 384}, {320, 384}, {160, 192}, {16, 0},
};
constexpr eng::u8 kTourCount = sizeof(kTour) / sizeof(kTour[0]);

struct DemoGame {
	playfield::FlatScrollPlayfield m_pf {};
	playfield::XlimitedDisplayComposer m_comp {};
	eng::debug::HostHud m_hud {};
	eng::u16 m_palette[8] {};
	eng::u16 m_fire_x = kFireWorldX;
	eng::u16 m_fire_y = kFireWorldY;
	eng::u16 m_fire_frames[4][kFirePlaneWords * 3u] {};
	/// Recorrido cerrado por longitud de arco: 8 segmentos × 32 muestras.
	eng::scene::ArcPath<512, eng::s32> m_path {};
	eng::u32 m_dist_q8 = 0u;    ///< distancia recorrida (Q8)
	eng::u16 m_stop_frames = 0u; ///< frames restantes de parada
	eng::u16 m_run_frames = 0u;  ///< frames desde la última parada
	eng::s32 m_cam_x = 16;
	eng::s32 m_cam_y = 0;
	bool m_ready = false;

	/// Cuece la Catmull-Rom a una polilínea densa y mide su longitud de arco.
	/// El sampling (32 puntos por tramo) hace que el error de interpolación sea
	/// inferior a 1 px; el avance por frame usa la tabla, no `t` del segmento.
	void build_path() {
		constexpr eng::u16 kSamplesPerSegment = 32u;
		m_path.clear();
		for (eng::u8 seg = 0u; seg < kTourCount; ++seg) {
			const eng::u8 i0 = static_cast<eng::u8>((seg + kTourCount - 1u) % kTourCount);
			const eng::u8 i1 = seg;
			const eng::u8 i2 = static_cast<eng::u8>((seg + 1u) % kTourCount);
			const eng::u8 i3 = static_cast<eng::u8>((seg + 2u) % kTourCount);
			const eng::s32 x0 = static_cast<eng::s32>(kTour[i0].x) << 8;
			const eng::s32 x1 = static_cast<eng::s32>(kTour[i1].x) << 8;
			const eng::s32 x2 = static_cast<eng::s32>(kTour[i2].x) << 8;
			const eng::s32 x3 = static_cast<eng::s32>(kTour[i3].x) << 8;
			const eng::s32 y0 = static_cast<eng::s32>(kTour[i0].y) << 8;
			const eng::s32 y1 = static_cast<eng::s32>(kTour[i1].y) << 8;
			const eng::s32 y2 = static_cast<eng::s32>(kTour[i2].y) << 8;
			const eng::s32 y3 = static_cast<eng::s32>(kTour[i3].y) << 8;
			for (eng::u16 k = 0u; k < kSamplesPerSegment; ++k) {
				const eng::s32 t = static_cast<eng::s32>(k) * 8; // Q8: 0..248
				(void)m_path.push({catmull_q8(x0, x1, x2, x3, t),
					     catmull_q8(y0, y1, y2, y3, t)});
			}
		}
		// Cierre: el primer punto repetido convierte la polilínea en bucle.
		(void)m_path.push({static_cast<eng::s32>(kTour[0].x) << 8,
			     static_cast<eng::s32>(kTour[0].y) << 8});
	}

	void init(eng::amiga::AmigaBackend& backend, eng::GameContext&) {
		eng::debug::mark_init_started(g_eng_run_status);
		if (!backend.configure_memory({224u * 1024u, 16u * 1024u, 0u})) {
			eng::amiga::mark_failed(eng::debug::BootFail::Memory);
			return;
		}
		if (!m_pf.begin(backend.memory_manager(),
				{kWorldW, kWorldH, kViewW, kViewH, kPlanes, kFetchBytes})) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		for (eng::u16 i = 0u; i < 8u; ++i) m_palette[i] = kPalette3[i];
		m_palette[6] = kFlowerCycle[0];
		m_palette[7] = kFireCycle[0];
		// Copia única del mundo planar al bitmap interleaved del playfield.
		eng::u8* dst = m_pf.bitmap().bytes().data();
		for (eng::u32 i = 0u; i < g_world3_size && i < TILED3_WORLD_BYTES; ++i) {
			dst[i] = g_world3[i];
		}
		build_fire_frames();
		build_path();
		playfield::XlimitedDisplayComposer::Config cfg {};
		cfg.palette = eng::PaletteWords {m_palette, 8u};
		cfg.copper_bytes = 1536u;
		cfg.planes = kPlanes;
		cfg.ddfstrt = 0x0030u; // fetch ancho: 42 B/fila (coincide con BPLMOD)
		cfg.ddfstop = 0x00d0u;
#if defined(DEMO_FREEZE_FIRE)
		// Diagnóstico: fija la cámara sobre la celda de fuego (tile 16,29) para
		// verificar la animación de paleta sin que el scroll la saque de plano.
		m_cam_x = 96;
		m_cam_y = 360;
#endif
		m_pf.cam_x().position = m_cam_x;
		m_pf.cam_y().position = m_cam_y;
		if (!m_comp.init(backend.memory_manager(), cfg) ||
		    !m_comp.compose(m_pf.hardware_view())) {
			eng::amiga::mark_failed(eng::debug::BootFail::Game);
			return;
		}
		m_comp.takeover(backend);
		m_ready = true;
		eng::amiga::mark_ready(kReadyDetail);
	}

	/// Índice de color del píxel de mundo en el bitmap interleaved ya cargado.
	eng::u8 world_index(eng::u16 wx, eng::u16 wy) const {
		const eng::u8* const px = m_pf.bitmap().bytes().data();
		const eng::u16 row_bytes = m_pf.bitmap().row_bytes();
		eng::u8 index = 0u;
		for (eng::u8 p = 0u; p < kPlanes; ++p) {
			const eng::u8 byte = px[(static_cast<eng::u32>(wy) * kPlanes + p) * row_bytes +
					   (wx >> 3u)];
			if ((byte & (0x80u >> (wx & 7u))) != 0u) index = static_cast<eng::u8>(index | (1u << p));
		}
		return index;
	}

	/// El índice 7 es la llama en el mapa compuesto. La silueta no está alineada
	/// a una celda: puede sobresalir unos píxeles hacia la izquierda. Se mide su
	/// caja real y se alinea a 16 px para que la copia planar sustituya la llama
	/// completa sin dejar restos del frame anterior.
	void find_fire_tile() {
		constexpr eng::u16 kScanLeft = kFireWorldX - 32u;
		constexpr eng::u16 kScanTop = kFireWorldY - 16u;
		constexpr eng::u16 kScanWidth = 96u;
		constexpr eng::u16 kScanHeight = 64u;
		eng::u16 min_x = 0xffffu;
		eng::u16 max_x = 0u;
		eng::u16 min_y = 0xffffu;
		eng::u16 max_y = 0u;
		eng::u16 count = 0u;
		for (eng::u16 y = 0u; y < kScanHeight; ++y) {
			for (eng::u16 x = 0u; x < kScanWidth; ++x) {
				const eng::u16 wx = static_cast<eng::u16>(kScanLeft + x);
				const eng::u16 wy = static_cast<eng::u16>(kScanTop + y);
				if (world_index(wx, wy) != 7u) continue;
				if (wx < min_x) min_x = wx;
				if (wx > max_x) max_x = wx;
				if (wy < min_y) min_y = wy;
				if (wy > max_y) max_y = wy;
				++count;
			}
		}
		if (count < 16u || max_x - min_x >= kFireTileW || max_y - min_y >= kFireTileH) {
			return;
		}
		m_fire_x = static_cast<eng::u16>(min_x & ~15u);
		m_fire_y = static_cast<eng::u16>(min_y & ~7u);
	}

	/// Construye cuatro frames de 32x16x3 desde el tile base, borrando la llama
	/// pintada y dibujando una silueta de 16x16 centrada en cada frame. La ventana
	/// completa se copia después, así que el fondo (piedra/tierra) queda intacto.
	void build_fire_frames() {
		find_fire_tile();
		eng::u8 base[kFireTileW * kFireTileH] {};
		eng::u16 histogram[8] {};
		for (eng::u16 y = 0u; y < kFireTileH; ++y) {
			for (eng::u16 x = 0u; x < kFireTileW; ++x) {
				const eng::u8 index = world_index(static_cast<eng::u16>(m_fire_x + x),
								  static_cast<eng::u16>(m_fire_y + y));
				base[y * kFireTileW + x] = index;
				++histogram[index];
			}
		}
		// El índice 7 está reservado a la llama: se sustituye por el color de
		// tierra dominante de la celda (no por negro) para no dejar un halo.
		eng::u8 background = 4u;
		eng::u16 background_count = 0u;
		for (eng::u8 i = 0u; i < 7u; ++i) {
			if (histogram[i] > background_count) {
				background_count = histogram[i];
				background = i;
			}
		}
		for (eng::u16 i = 0u; i < sizeof(base); ++i) {
			if (base[i] == 7u) base[i] = background;
		}
		// Máscaras de 16 px: bit 15 = píxel izquierdo del tile. Cada frame tiene
		// una silueta distinta con lenguas arriba y base ancha.
		static constexpr eng::u16 kFlame[4][kFireTileH] = {
			{0x0700u, 0x0f00u, 0x0f30u, 0x1e78u, 0x1e78u, 0x3ef0u,
			 0x3ff8u, 0x7ff8u, 0x7ff8u, 0x7ff8u, 0x3ff8u, 0x3ff8u,
			 0x1ff8u, 0x1ff0u, 0x0fe0u, 0x07c0u},
			{0x0380u, 0x0780u, 0x07b8u, 0x0f3cu, 0x0f3cu, 0x1f78u,
			 0x1ffcu, 0x3ffcu, 0x3ffcu, 0x3ffcu, 0x1ffcu, 0x1ffcu,
			 0x0ffcu, 0x0ff8u, 0x07f0u, 0x03e0u},
			{0x0e00u, 0x1e00u, 0x1e70u, 0x3cf0u, 0x3cf0u, 0x7de0u,
			 0x7ff0u, 0xfff0u, 0xfff0u, 0xfff0u, 0x7ff0u, 0x7ff0u,
			 0x3ff0u, 0x3fe0u, 0x1fc0u, 0x0f80u},
			{0x01c0u, 0x03c0u, 0x03dcu, 0x079eu, 0x079eu, 0x0fbcu,
			 0x0ffeu, 0x1ffeu, 0x1ffeu, 0x1ffeu, 0x0ffeu, 0x0ffeu,
			 0x07feu, 0x07fcu, 0x03f8u, 0x01f0u},
		};
		for (eng::u8 f = 0u; f < 4u; ++f) {
			eng::u8 pixels[kFireTileW * kFireTileH];
			for (eng::u16 i = 0u; i < sizeof(pixels); ++i) pixels[i] = base[i];
			for (eng::u16 y = 0u; y < kFireTileH; ++y) {
				const eng::u32 flame = static_cast<eng::u32>(kFlame[f][y]) << 8;
				for (eng::u16 x = 0u; x < kFireTileW; ++x) {
					if ((flame & (0x80000000u >> x)) != 0u) {
						pixels[y * kFireTileW + x] = 7u;
					}
				}
			}
			for (eng::u8 p = 0u; p < kPlanes; ++p) {
				for (eng::u16 y = 0u; y < kFireTileH; ++y) {
					eng::u32 word = 0u;
					for (eng::u16 x = 0u; x < kFireTileW; ++x) {
						if ((pixels[y * kFireTileW + x] & (1u << p)) != 0u) {
							word = word | (0x80000000u >> x);
						}
					}
					const eng::u16 word_index = static_cast<eng::u16>(p * kFirePlaneWords + y * 2u);
					m_fire_frames[f][word_index] = static_cast<eng::u16>(word >> 16u);
					m_fire_frames[f][word_index + 1u] = static_cast<eng::u16>(word & 0xffffu);
				}
			}
		}
	}

	void draw_fire(eng::amiga::AmigaBackend& backend, eng::u32 tick) {
		(void)backend;
		// 4 frames a 12,5 fps: el arte de la llama cambia cada 4 campos, mientras
		// el scroll sigue actualizando la cámara a 50 fps.
		if ((tick & 3u) != 0u) return;
		eng::u8* const dst = m_pf.bitmap().bytes().data();
		const eng::u16 row_bytes = m_pf.bitmap().row_bytes();
		const eng::u16* const frame = &m_fire_frames[(tick >> 2) & 3u][0];
		for (eng::u8 p = 0u; p < kPlanes; ++p) {
			for (eng::u16 y = 0u; y < kFireTileH; ++y) {
				// El offset de word debe ser par: m_fire_x está alineado a 16 px
				// para que `u16*` no caiga en una dirección impar (address error).
				eng::u16* const row = reinterpret_cast<eng::u16*>(
					dst + (static_cast<eng::u32>(m_fire_y + y) * kPlanes + p) *
						row_bytes + (m_fire_x >> 3u));
				const eng::u16 source = static_cast<eng::u16>(p * kFirePlaneWords + y * 2u);
				row[0] = frame[source];
				row[1] = frame[source + 1u];
			}
		}
	}

	/// Catmull-Rom cerrado sobre `kTour`; el paso Q8 se fija para ~6 px/frame
	/// (la longitud se aproxima con Manhattan, suficiente para una visita suave).
	void update(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (!m_ready) return;
#if defined(DEMO_FREEZE_FIRE)
		const eng::u32 tick = context.frame.frame_index;
		m_palette[6] = kFlowerCycle[(tick >> 3) & 3u];
		m_palette[7] = kFireCycle[(tick >> 2) & 3u];
		draw_fire(backend, tick);
		return;
#else
		// Avance **por longitud de arco**: la tabla ya tiene la distancia real
		// entre muestras de la Catmull-Rom, así que cada frame avanza los mismos
		// px aunque la curva acelere en los cuspides. Las paradas congelan la
		// distancia, no el reloj: las flores siguen animando.
		if (m_stop_frames != 0u) {
			--m_stop_frames;
		} else if (m_path.valid()) {
			m_dist_q8 += static_cast<eng::u32>(kScrollPxPerFrame) << 8;
			if (m_dist_q8 >= m_path.total_q8()) {
				m_dist_q8 -= m_path.total_q8();
				m_stop_frames = kStopFrames;
				m_run_frames = 0u;
			} else if (++m_run_frames >= kStopEveryFrames) {
				m_run_frames = 0u;
				m_stop_frames = kStopFrames;
			}
		}
		eng::math::Vec<2, eng::s32> cam_q8 {};
		if (m_path.sample(m_dist_q8, cam_q8)) {
			m_cam_x = cam_q8.v[0] >> 8;
			m_cam_y = cam_q8.v[1] >> 8;
		}
		// 16 px de guarda de fetch a la izquierda: el DDF $30 empieza 16 px antes
		// de la ventana y el bitmap del mundo no tiene margen negativo.
		if (m_cam_x < 16) m_cam_x = 16;
		if (m_cam_x > static_cast<eng::s32>(kWorldW - kViewW)) {
			m_cam_x = kWorldW - kViewW;
		}
		if (m_cam_y < 0) m_cam_y = 0;
		if (m_cam_y > static_cast<eng::s32>(kWorldH - kViewH)) {
			m_cam_y = kWorldH - kViewH;
		}
		m_pf.cam_x().position = m_cam_x;
		m_pf.cam_y().position = m_cam_y;
		// Las flores ciclan a ~6 fps y la llama cambia color y silueta cada
		// cuatro campos. El agua no se apaga al reanudar el scroll (evita el
		// salto azul al salir de la parada).
		const eng::u32 f = context.frame.frame_index;
		m_palette[6] = kFlowerCycle[(f >> 3) & 3u];
		m_palette[7] = kFireCycle[(f >> 2) & 3u];
		draw_fire(backend, f);
#endif
	}

	void render(eng::amiga::AmigaBackend& backend, eng::GameContext& context) {
		if (m_ready) {
			if (!m_comp.compose(m_pf.hardware_view())) {
				m_ready = false;
				eng::amiga::mark_failed(eng::debug::BootFail::Game);
				return;
			}
			m_comp.install(backend);
			eng::util::TextLine<96> stats;
			stats << "X=" << m_cam_x << " Y=" << m_cam_y
			      << " D=" << (m_dist_q8 >> 8) << " P=" << m_stop_frames;
#if defined(DEMO_FREEZE_FIRE)
			stats << " F=" << m_fire_x << "," << m_fire_y;
#endif
			m_hud.draw(backend.debug(), "209 TILED 3BPP", kVersion,
				   context.frame.frame_index, eng::debug::prof_clock(),
				   stats.c_str());
		}
		eng::debug::probe_when_ready(g_eng_run_status, context.frame.frame_index);
	}
};

} // namespace

int main() {
	eng::amiga::ensure_boot();
	eng::amiga::AmigaBackend backend {};
	DemoGame game {};
	eng::Engine engine {backend, game};
	if (!backend.takeover_system()) return 0;
	engine.run_frames(0xffffu);
	return 0;
}
