// Plantilla de juego del engine (Amiga): un juego 2D cerrado **solo con el contrato D**.
//
// Segunda consumidora D-only (ademas de games/700_arkanoid): usa unicamente
// <eng/api/game_api.hpp>, eng::run_game, escenas D, Screen y el input del App. No hay
// registros, FramePlan, SceneResources, compose, memoria ni copperlist en el codigo de juego.
//
//   bash ./tools/build/build-demo.sh games/000_template --debug
//   bash ./tools/run/run-demo.sh games/000_template

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u16 kBoxPx = 32u;
/// La escena de titulo cede el control tras este n de frames (3 s a 50 fps) o al pulsar fuego.
constexpr eng::u32 kTitleFrames = 150u;

/// HUD minimo de la plantilla: texto fijo en la franja inferior con `text_words` (D).
void draw_template_hud(eng::Screen& s) {
	(void)s.text_words(16, static_cast<eng::s32>(kHeight - 8u), "TEMPLATE", 2u);
}

/// **Escena de juego**: describe que quiere (dibujar, mover, animar); el engine decide como.
struct PlayScene : eng::Scene {
	eng::s16 m_x = 144;
	eng::s16 m_y = 112;
	// Animacion de juego (sin assets): 4 frames a 6 frames de juego cada uno.
	static constexpr eng::u8 kFrames[] = {0u, 1u, 2u, 3u};
	static constexpr eng::u8 kDurations[] = {6u, 6u, 6u, 6u};
	eng::Anim m_anim {eng::Span<const eng::u8> {kFrames, 4u},
			  eng::Span<const eng::u8> {kDurations, 4u}};
	eng::s16 m_prev_x = 144;
	eng::s16 m_prev_y = 112;
	bool m_drawn = false;
	bool m_hud_drawn = false;

	void update(auto& app) {
		// Entrada: la escena lee el estado del pad; no sondea hardware.
		const auto& in = app.input();
		if (in.pad0.left) m_x = static_cast<eng::s16>(m_x - 16);
		if (in.pad0.right) m_x = static_cast<eng::s16>(m_x + 16);
		if (in.pad0.up) m_y = static_cast<eng::s16>(m_y - 16);
		if (in.pad0.down) m_y = static_cast<eng::s16>(m_y + 16);
		m_anim.update();
	}

	void render(auto& app) {
		auto s = app.screen();
		// El fondo azul (indice 0) se limpia UNA vez al entrar; al moverse solo se borra la
		// caja anterior (32x32) y se rellena la nueva. Un clear a pantalla completa por frame
		// consume dos campos en A500; este camino deja el bucle a 50 Hz.
		if (!m_drawn) {
			(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
			(void)s.fill_box(eng::Box {m_x, m_y, kBoxPx, kBoxPx}, 3u);
			m_prev_x = m_x;
			m_prev_y = m_y;
			m_drawn = true;
		} else {
			if (m_x != m_prev_x || m_y != m_prev_y) {
				(void)s.clear_box(eng::Box {m_prev_x, m_prev_y, kBoxPx, kBoxPx});
				(void)s.fill_box(eng::Box {m_x, m_y, kBoxPx, kBoxPx}, 3u);
				m_prev_x = m_x;
				m_prev_y = m_y;
			}
			if (!m_hud_drawn) {
				// `text_words` es inmediato: se pinta un frame despues de los clear/fill
				// diferidos para que `present` no lo borre.
				draw_template_hud(s);
				m_hud_drawn = true;
			}
		}
		app.present();
	}
};
constexpr eng::u8 PlayScene::kFrames[];
constexpr eng::u8 PlayScene::kDurations[];

/// **Escena de titulo**: espera fuego (o un tiempo) y cede a la de juego con `set_scene`.
struct TitleScene : eng::Scene {
	PlayScene* play = nullptr;
	eng::u32 m_frames = 0u;
	bool m_drawn = false;
	bool m_hud_drawn = false;

	void update(auto& app) {
		if (++m_frames >= kTitleFrames || app.input().pad0.fire) {
			if (play != nullptr && !app.set_scene(*play)) {
				app.request_stop(); // sin hueco en la pila: salida ordenada
			}
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		// El titulo es estatico: se dibuja una sola vez (el buffer persiste).
		if (!m_drawn) {
			m_drawn = true;
			(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
			(void)s.fill_box(eng::Box {48, 112, 224u, 32u}, 4u); // "logo" verde
		} else if (!m_hud_drawn) {
			draw_template_hud(s);
			m_hud_drawn = true;
		}
		app.present();
	}
};

/// **El juego**: composition root del contrato D que empuja la escena de titulo.
struct TemplateGame {
	PlayScene m_play {};
	TitleScene m_title {};

	void init(auto& app) {
		m_title.play = &m_play;
		if (!app.push_scene(m_title)) {
			app.request_stop();
		}
	}
};

} // namespace

int main() {
	// Display declarativo: geometria + paleta. Sin registros ni copperlist en el juego.
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = 4u;
	// `clear_box` borra a indice 0: el fondo azul es el color 0 de la paleta.
	display.palette.color[0] = 0x00fu;
	display.palette.color[1] = 0x00fu;
	display.palette.color[2] = 0xfffu;
	display.palette.color[3] = 0xf00u;
	display.palette.color[4] = 0x0f0u;
	display.name = "TEMPLATE";
	display.number = 0u;
	display.version_major = 1u;
	display.version_minor = 0u;

	TemplateGame game {};
	return eng::run_game(game, display);
}
