// Ejemplo de contrato v0.1: ciclo de vida completo (título -> juego -> game over) usando solo
// <eng/api/game_api.hpp>. Compila y (en host/contrato) ejecuta unos frames acotados con
// `eng::run_game`; en Amiga corre el bucle real con el mismo código.
//
// Compilar/ejecutar: node tests/contract/api_v1/run.mjs

#include <cstdio>

#include <eng/api/game_api.hpp>

namespace {

/// Estado lógico compartido entre escenas del ejemplo (puntuación, vidas y evidencia del ciclo).
struct GameState {
	int score = 0;
	int lives = 3;
	bool title_entered = false;
	bool play_entered = false;
	bool over_entered = false;
};

struct GameOverScene;
struct PlayScene;

/// Escena de título: música en `enter`, espera fuego (o unos frames) y pasa a juego.
struct TitleScene : eng::Scene {
	GameState* state = nullptr;
	PlayScene* play = nullptr;

	void enter(auto& app) {
		state->title_entered = true;
		(void)app.play_music("theme");
	}
	void update(auto& app) {
		if (app.input().pad0.fire || app.frame() >= 2u) {
			(void)app.set_scene(*play);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		(void)s.clear_box(eng::Box {0, 0, 320u, 256u});
		(void)s.text(96, 108, "ARKANOID", 2u);
		(void)s.text(84, 132, "PRESS FIRE", 3u);
		app.present();
	}
};

/// Escena de juego: entrada por pad/ratón, puntuación/vidas en texto y salto a game over.
struct PlayScene : eng::Scene {
	GameState* state = nullptr;
	GameOverScene* over = nullptr;
	eng::s16 paddle_x = 144;

	void enter(auto& app) {
		state->play_entered = true;
		state->score = 0;
		state->lives = 3;
		(void)app.play_music("theme");
	}
	void update(auto& app) {
		const auto& in = app.input();
		if (in.pad0.left || in.mouse.dx < 0) paddle_x = static_cast<eng::s16>(paddle_x - 4);
		if (in.pad0.right || in.mouse.dx > 0) paddle_x = static_cast<eng::s16>(paddle_x + 4);
		paddle_x = eng::util::clamp<eng::s16>(paddle_x, 0, 288);
		if (app.frame() == 4u) {
			state->score += 100;
			(void)app.play_sfx("brick");
		}
		if (app.frame() >= 6u) {
			(void)app.set_scene(*over);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		(void)s.clear_box(eng::Box {0, 0, 320u, 256u});
		(void)s.fill_box(eng::Box {paddle_x, 232, 32u, 8u}, 4u);
		(void)s.fill_box(eng::Box {152, 200, 8u, 8u}, 3u);
		(void)s.text(8, 8, "SCORE 000000", 2u);
		(void)s.text(8, 24, "LIVES 3", 2u);
		app.present();
	}
};

/// Escena de game over: muestra la puntuación final y vuelve al título.
struct GameOverScene : eng::Scene {
	GameState* state = nullptr;
	TitleScene* title = nullptr;

	void enter(auto& app) {
		state->over_entered = true;
		(void)app.stop_music();
		(void)app.play_sfx("gameover");
	}
	void update(auto& app) {
		if (app.input().pad0.fire || app.frame() >= 10u) {
			(void)app.set_scene(*title);
		}
	}
	void render(auto& app) {
		auto s = app.screen();
		(void)s.clear_box(eng::Box {0, 0, 320u, 256u});
		(void)s.text(96, 104, "GAME OVER", 3u);
		if (state->score > 0) {
			(void)s.text(88, 128, "SCORE 100", 2u);
		}
		app.present();
	}
};

/// Juego de ejemplo: *composition root* que empuja la escena inicial.
struct LifecycleGame {
	GameState state {};
	TitleScene title {};
	PlayScene play {};
	GameOverScene over {};

	void init(auto& app) {
		title.state = &state;
		title.play = &play;
		play.state = &state;
		play.over = &over;
		over.state = &state;
		over.title = &title;
		(void)app.push_scene(title);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.color_depth = 4u;
	display.name = "CONTRACT LIFECYCLE";
	display.number = 0u;
	display.version_major = 1u;
	display.version_minor = 0u;
	display.palette.color[1] = 0x00fu;
	display.palette.color[2] = 0xfffu;
	display.palette.color[3] = 0x0f0u;
	display.palette.color[4] = 0xf00u;

	LifecycleGame game {};
	const int rc = eng::run_game(game, display);
	if (rc != 0) {
		std::printf("FAIL: run_game devolvio %d\n", rc);
		return 1;
	}
	if (!game.state.title_entered || !game.state.play_entered || !game.state.over_entered) {
		std::printf("FAIL: ciclo incompleto (title=%d play=%d over=%d)\n",
			    game.state.title_entered ? 1 : 0, game.state.play_entered ? 1 : 0,
			    game.state.over_entered ? 1 : 0);
		return 1;
	}
	std::printf("OK: contrato v0.1 ciclo de vida (titulo -> juego -> game over).\n");
	return 0;
}
