// ============================================================================
// Test HOST-528: LevelFile (MapBundle async desde fichero -> Level validado).
// ============================================================================
#include <cstdio>
#include <cstring>

#include <eng/api/level_file.hpp>
#include <eng/core/data/byte_order.hpp>

namespace {

eng::u8 g_bundle[84] {};
eng::u8 g_bad[84] {};
eng::u32 g_cookie[32] {};
int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

const eng::u8* source(eng::os::FileHandle h) {
	if (h == 30u) return g_bundle;
	if (h == 31u) return g_bad;
	return nullptr;
}

} // namespace

namespace eng::os {
FileHandle file_open(const char* path, FileMode) {
	if (path == nullptr) return 0u;
	if (std::strcmp(path, "mem://bundle") == 0) return 30u;
	if (std::strcmp(path, "mem://bad") == 0) return 31u;
	return 0u;
}
void file_close(FileHandle) {}
eng::u32 file_size(FileHandle h) { return source(h) == nullptr ? 0u : 84u; }
bool file_read_async(FileHandle h, eng::Span<eng::u8> dst, eng::u32, const IoNotify& n) {
	const eng::u8* src = source(h);
	if (src == nullptr) return false;
	const eng::u32 count = 84u < dst.size() ? 84u : static_cast<eng::u32>(dst.size());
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

static void make_v1_bundle(eng::u8* out, char magic0, eng::u16 version) {
	std::memset(out, 0, 84u);
	out[0] = magic0;
	out[1] = 'M';
	out[2] = 'A';
	out[3] = 'P';
	eng::write_be16(out + 4, version);
	out[8] = 16u;
	out[9] = 16u;
	out[10] = 1u;
	eng::write_be16(out + 12, 1u);
	eng::write_be16(out + 14, 2u);
	eng::write_be16(out + 16, 2u);
	eng::write_be32(out + 24, 40u);
	eng::write_be32(out + 28, 72u);
	eng::write_be32(out + 32, 84u);
	const eng::u32 at = 40u;
	eng::write_be16(out + at + 0u, 0u);
	eng::write_be16(out + at + 2u, 0u);
	eng::write_be16(out + at + 4u, 2u);
	eng::write_be16(out + at + 6u, 2u);
	eng::write_be16(out + at + 16u, 0xffffu);
	eng::write_be32(out + at + 20u, 76u);
	eng::write_be32(out + at + 24u, 8u);
	eng::write_be16(out + 72u, 0x0123u);
	eng::write_be16(out + 74u, 0x0456u);
	eng::write_be16(out + 76u, 1u);
	eng::write_be16(out + 78u, 2u);
	eng::write_be16(out + 80u, 0u);
	eng::write_be16(out + 82u, 1u);
}

int main() {
	std::printf("== HOST-528 level_file ==\n");
	make_v1_bundle(g_bundle, 'E', 1u);
	make_v1_bundle(g_bad, 'X', 1u);

	eng::LevelFile<128u> file(6u);
	check(file.capacity() == 128u && !file.done() && !file.failed() && !file.level().valid(), "estado inicial");
	eng::LevelOpenOptions options {};
	options.viewport_w = 32u;
	options.viewport_h = 16u;
	check(file.begin("mem://bundle", options) && file.pending() && !file.done() && file.bytes().empty(), "begin pendiente");
	eng::os::Msg foreign {};
	foreign.type = eng::os::MsgType::FileDone;
	foreign.payload.file.cookie = 0x1234u;
	check(!file.on_msg(foreign), "mensaje ajeno ignorado");
	check(file.on_msg(done_msg(g_cookie[30], 84)) && file.done() && !file.failed(), "bundle abierto");
	const eng::Level& level = file.level();
	check(level.valid() && level.base().width == 2u && level.base().height == 2u, "geometría base");
	check(level.base().tile_at(0u, 0u) == 1u && level.base().tile_at(1u, 1u) == 1u, "celdas decodificadas");
	check(level.asset().palette_word(0u) == 0x0123u && level.asset().palette_word(1u) == 0x0456u,
	      "paleta del bundle");
	check(file.bytes().size() == 84u, "bytes disponibles tras done");

	file.reset();
	check(!file.done() && !file.failed() && file.bytes().empty() && !file.level().valid(), "reset invalida vista y nivel");

	check(!file.begin("mem://missing") && file.failed() && !file.done(), "fichero ausente falla");
	check(file.begin("mem://bad") && file.on_msg(done_msg(g_cookie[31], 84)) && !file.done() && file.failed(),
	      "bundle inválido falla en Level::open");
	check(file.level().error() == eng::LevelError::InvalidBundle, "error de bundle inválido");

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: LevelFile (MapBundle async -> Level, opciones, reset y errores) validado.\n");
	return 0;
}
