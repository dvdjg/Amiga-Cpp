// ============================================================================
// Test HOST-526: TilemapFile (banco + celdas desde fichero, vista tipada).
// ============================================================================
#include <cstdio>
#include <cstring>

#include <eng/api/tilemap_file.hpp>

namespace {

eng::u8 g_bank[64] {};
eng::u8 g_cells[16] {};
eng::u32 g_cookie[16] {};
int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

} // namespace

namespace eng::os {
FileHandle file_open(const char* path, FileMode) {
	if (path == nullptr) return 0u;
	if (std::strcmp(path, "mem://bank") == 0) return 10u;
	if (std::strcmp(path, "mem://cells") == 0) return 11u;
	return 0u;
}
void file_close(FileHandle) {}
eng::u32 file_size(FileHandle h) { return h == 10u ? 64u : (h == 11u ? 16u : 0u); }
bool file_read_async(FileHandle h, eng::Span<eng::u8> dst, eng::u32, const IoNotify& n) {
	const eng::u8* src = h == 10u ? g_bank : (h == 11u ? g_cells : nullptr);
	const eng::u32 total = h == 10u ? 64u : (h == 11u ? 16u : 0u);
	if (src == nullptr) return false;
	const eng::u32 count = total < dst.size() ? total : static_cast<eng::u32>(dst.size());
	for (eng::u32 i = 0u; i < count; ++i) dst[i] = src[i];
	if (h < 16u) g_cookie[h] = n.cookie;
	return true;
}
} // namespace eng::os

static eng::os::Msg done_msg(eng::u32 cookie, eng::s32 result) {
	eng::os::Msg m {};
	m.type = eng::os::MsgType::FileDone;
	m.payload.file.cookie = cookie;
	m.payload.file.result = result;
	return m;
}

int main() {
	std::printf("== HOST-526 tilemap_file ==\n");
	eng::u16 cells[8] {};
	for (eng::u16 i = 0u; i < 8u; ++i) cells[i] = static_cast<eng::u16>(10u + i);
	std::memcpy(g_cells, cells, sizeof(cells));
	for (eng::u8 i = 0u; i < 64u; ++i) g_bank[i] = i;

	eng::TilemapFile<64u, 16u> map(1u, 2u);
	check(map.begin("mem://bank", "mem://cells", 16u, 2u, 2u), "begin lanza banco y celdas");
	check(map.pending() && !map.done() && !map.view().valid(), "pendiente sin vista");
	check(map.on_msg(done_msg(g_cookie[10], 64)), "primer FileDone completa banco");
	check(!map.done(), "falta el fichero de celdas");
	check(map.on_msg(done_msg(g_cookie[11], 16)), "segundo FileDone completa celdas");
	check(map.done() && !map.failed(), "TilemapFile listo");
	const eng::playfield::TilemapView view = map.view();
	check(view.valid() && view.cols == 2u && view.rows == 2u &&
	      view.bank_stride_words == 16u && view.tile_at(1u, 1u) == cells[3],
	      "vista de tilemap con celdas decodificadas");
	check(view.bank != nullptr && view.tiles != nullptr && view.tiles[0] == cells[0],
	      "vista apunta a los buffers");

	map.reset();
	check(!map.done() && !map.pending() && !map.view().valid(), "reset invalida la vista");
	check(!map.begin("mem://bank", "mem://missing", 16u, 2u, 2u), "begin falla si falta un fichero");
	check(!map.begin("mem://bank", "mem://cells", 0u, 2u, 2u), "begin rechaza stride 0");
	check(!map.begin("mem://bank", "mem://cells", 16u, 0u, 2u), "begin rechaza cero columnas");

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: TilemapFile (banco+celdas async, vista y errores) validado.\n");
	return 0;
}
