// ============================================================================
// Test HOST-527: PaletteFile (paleta async big-endian a palabras Amiga).
// ============================================================================
#include <cstdio>
#include <cstring>

#include <eng/res/palette_file.hpp>

namespace {

eng::u8 g_valid[8] {0x01, 0x23, 0x0a, 0xbc, 0x0f, 0xff, 0x00, 0x00};
eng::u8 g_odd[3] {0x12, 0x34, 0x56};
eng::u8 g_big[10] {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
eng::u32 g_cookie[32] {};
int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

const eng::u8* source(eng::os::FileHandle h, eng::u32& size) {
	if (h == 20u) { size = 8u; return g_valid; }
	if (h == 21u) { size = 3u; return g_odd; }
	if (h == 22u) { size = 10u; return g_big; }
	size = 0u;
	return nullptr;
}

} // namespace

namespace eng::os {
FileHandle file_open(const char* path, FileMode) {
	if (path == nullptr) return 0u;
	if (std::strcmp(path, "mem://valid") == 0) return 20u;
	if (std::strcmp(path, "mem://odd") == 0) return 21u;
	if (std::strcmp(path, "mem://big") == 0) return 22u;
	return 0u;
}
void file_close(FileHandle) {}
eng::u32 file_size(FileHandle h) {
	eng::u32 size = 0u;
	(void)source(h, size);
	return size;
}
bool file_read_async(FileHandle h, eng::Span<eng::u8> dst, eng::u32, const IoNotify& n) {
	eng::u32 total = 0u;
	const eng::u8* src = source(h, total);
	if (src == nullptr) return false;
	const eng::u32 count = total < dst.size() ? total : static_cast<eng::u32>(dst.size());
	for (eng::u32 i = 0u; i < count; ++i) dst[i] = src[i];
	if (h < 32u) g_cookie[h] = n.cookie;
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
	std::printf("== HOST-527 palette_file ==\n");
	eng::res::PaletteFile<4u> pal(5u);
	check(pal.capacity() == 4u && !pal.done() && !pal.failed() && pal.words().empty(), "estado inicial");
	check(pal.begin("mem://valid") && pal.pending() && !pal.done() && pal.words().empty(), "begin pendiente");
	eng::os::Msg foreign {};
	foreign.type = eng::os::MsgType::FileDone;
	foreign.payload.file.cookie = 0x1234u;
	check(!pal.on_msg(foreign), "mensaje ajeno ignorado");
	check(pal.on_msg(done_msg(g_cookie[20], 8)) && pal.done() && !pal.failed(), "paleta lista");
	check(pal.count() == 4u && pal.words().size() == 4u && pal.received() == 8u, "conteo y bytes");
	const eng::PaletteWords words = pal.words();
	check(words.data() != nullptr && words.data()[0] == 0x0123u && words.data()[1] == 0x0abcu &&
	      words.data()[2] == 0x0fffu && words.data()[3] == 0x0000u, "decodificacion big-endian");

	pal.reset();
	check(!pal.done() && !pal.failed() && pal.count() == 0u && pal.words().empty(), "reset invalida la vista");

	check(pal.begin("mem://odd") && pal.on_msg(done_msg(g_cookie[21], 3)) && !pal.done() && pal.failed(),
	      "tamano impar falla");
	pal.reset();
	check(!pal.begin("mem://missing") && pal.failed() && !pal.done(), "fichero ausente falla");
	check(pal.begin("mem://big") && pal.on_msg(done_msg(g_cookie[22], 10)) && !pal.done() && pal.failed(),
	      "fichero mayor que MaxColors falla sin truncar");

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: PaletteFile (async big-endian, vista, reset y errores) validado.\n");
	return 0;
}
