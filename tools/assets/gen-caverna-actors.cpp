// Genera los bitmaps de actores de 500 usados por 703_caverna_stage (16x16x2 interleaved).
// Cada frame es 16 filas x 2 planos (DAT/DATB) = 64 B; color 0 transparente.
#include <cstdio>
#include <fstream>

#include "../../games/500_caverna/src/caverna_art.hpp"

namespace {
void write_bmp(const char* path, eng::u8 type, eng::u8 phase) {
	eng::u16 words[64] {};
	caverna_art::write_actor_art(eng::Span<eng::u16> {words, 32u}, 0u, type, phase);
	std::ofstream out(path, std::ios::binary);
	for (eng::u32 i = 0u; i < 32u; ++i) {
		out.put(static_cast<char>((words[i] >> 8u) & 0xffu));
		out.put(static_cast<char>(words[i] & 0xffu));
	}
}
} // namespace

int main() {
	caverna_art::build();
	write_bmp("games/703_caverna_stage/assets/player.bpl", 0u, 0u);
	write_bmp("games/703_caverna_stage/assets/enemy1.bpl", 1u, 0u);
	write_bmp("games/703_caverna_stage/assets/enemy2.bpl", 2u, 0u);
	write_bmp("games/703_caverna_stage/assets/enemy3.bpl", 3u, 0u);
	write_bmp("games/703_caverna_stage/assets/bullet.bpl", 4u, 0u);
	return 0;
}
