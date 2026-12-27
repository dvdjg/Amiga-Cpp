#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Compila y ejecuta los tests HOST del subconjunto logico con MSVC (cl.exe).
#
# Pensado para Windows con Visual Studio (vswhere + vcvars64.bat). A diferencia
# de tools/run-host-tests.sh (GCC/Clang en bash), aqui se genera un .bat que
# llama una vez a vcvars64 y compila cada tests/host/<cat>/NNN_*/src/main.cpp.
#
# Dialecto: /std:c++23 si el compilador es 19.52+ (VS 14.52+); si no, cae a
# /std:c++latest (VS 14.51). Se puede forzar con MSVC_STD=c++23|c++latest.
#
# Uso:
#   bash tools/run-host-tests-msvc.sh [--category <cat>]... [tests/host/<cat>/NNN_nombre ...]
#   Sin argumentos: categorias del subconjunto header-only (core ai sim rpg adv).
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/out/msvc-host-tests"
CATS=()
ARGS=()
while [ "$#" -gt 0 ]; do
	case "$1" in
		--category) CATS+=("${2:-}"); shift 2 ;;
		--category=*) CATS+=("${1#*=}"); shift ;;
		*) ARGS+=("$1"); shift ;;
	esac
done
if [ "${#CATS[@]}" -eq 0 ] && [ "${#ARGS[@]}" -eq 0 ]; then
	CATS=(core ai sim rpg adv)
fi

find_vcvars() {
	local vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
	if [ ! -f "$vswhere" ]; then
		vswhere="/c/Program Files/Microsoft Visual Studio/Installer/vswhere.exe"
	fi
	if [ ! -f "$vswhere" ]; then
		echo "ERROR: no se encontro vswhere.exe" >&2
		return 1
	fi
	local inst
	inst="$("$vswhere" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | tr -d '\r')"
	if [ -z "$inst" ] || [ ! -f "$inst/VC/Auxiliary/Build/vcvars64.bat" ]; then
		echo "ERROR: no se encontro una instalacion de VS con MSVC/VC tools" >&2
		return 1
	fi
	# Ruta Windows para cmd.exe
	printf '%s\n' "$(cygpath -w "$inst/VC/Auxiliary/Build/vcvars64.bat" 2>/dev/null || echo "$inst/VC/Auxiliary/Build/vcvars64.bat")"
}

VCVARS="$(find_vcvars)"
WIN_ROOT="$(cygpath -w "$ROOT")"
mkdir -p "$BUILD_DIR"
WIN_BUILD="$(cygpath -w "$BUILD_DIR")"

# Lista de tests
TESTS=()
if [ "${#ARGS[@]}" -gt 0 ]; then
	for t in "${ARGS[@]}"; do
		TESTS+=("$ROOT/$t")
	done
else
	for cat in "${CATS[@]}"; do
		cat_dir="$ROOT/tests/host/$cat"
		if [ ! -d "$cat_dir" ]; then
			echo "ERROR: no existe la categoria '$cat' ($cat_dir)" >&2
			exit 1
		fi
		while IFS= read -r d; do
			TESTS+=("$d")
		done < <(find "$cat_dir" -type d -name '[0-9][0-9][0-9]_*' | sort)
	done
fi
if [ "${#TESTS[@]}" -eq 0 ]; then
	echo "ERROR: no hay tests que compilar." >&2
	exit 1
fi

BAT="$BUILD_DIR/run-host-tests-msvc.bat"
RESULTS="$BUILD_DIR/results.txt"
: >"$RESULTS"
WIN_RESULTS="$(cygpath -w "$RESULTS")"

emit_bat() {
	local std="$1"
	local idx=0
	printf '@echo off\r\n'
	printf 'call "%s" >nul\r\n' "$VCVARS"
	printf 'if errorlevel 1 exit /b 1\r\n'
	for t in "${TESTS[@]}"; do
		local name src log exe obj win_src win_exe win_log win_obj
		name="$(basename "$t")"
		src="$t/src/main.cpp"
		if [ ! -f "$src" ]; then
			continue
		fi
		idx=$((idx + 1))
		log="$BUILD_DIR/$name.log"
		exe="$BUILD_DIR/$name.exe"
		obj="$BUILD_DIR/obj"
		mkdir -p "$obj"
		win_src="$(cygpath -w "$src")"
		win_exe="$(cygpath -w "$exe")"
		win_log="$(cygpath -w "$log")"
		win_obj="$(cygpath -w "$obj")\\\\"
		# Etiquetas por test en vez de bloques `if (...) else (...)`: cmd.exe se
		# confunde con paréntesis anidados y redirecciones dentro de bloques.
		printf 'echo ==> [%s]\r\n' "$name"
		printf 'cl /nologo /std:%s /permissive- /Zc:__cplusplus /EHsc /W3 /O2 /utf-8 /I"%s\\engine\\include" /Fe:"%s" /Fo:"%s" "%s" >"%s" 2>&1\r\n' \
			"$std" "$WIN_ROOT" "$win_exe" "$win_obj" "$win_src" "$win_log"
		printf 'if errorlevel 1 goto :c_fail_%d\r\n' "$idx"
		printf '"%s" >"%s" 2>&1\r\n' "$win_exe" "$win_log"
		printf 'if errorlevel 1 goto :r_fail_%d\r\n' "$idx"
		printf 'type "%s"\r\n' "$win_log"
		printf '>>"%s" echo 0 %s\r\n' "$WIN_RESULTS" "$name"
		printf 'goto :next_%d\r\n' "$idx"
		printf ':c_fail_%d\r\n' "$idx"
		printf 'type "%s"\r\n' "$win_log"
		printf 'echo COMPILA: [%s] fallo de compilacion\r\n' "$name"
		printf '>>"%s" echo 2 %s\r\n' "$WIN_RESULTS" "$name"
		printf 'goto :next_%d\r\n' "$idx"
		printf ':r_fail_%d\r\n' "$idx"
		printf 'type "%s"\r\n' "$win_log"
		printf 'echo FALLO: [%s] (exit 1)\r\n' "$name"
		printf '>>"%s" echo 1 %s\r\n' "$WIN_RESULTS" "$name"
		printf ':next_%d\r\n' "$idx"
	done
	printf 'exit /b 0\r\n'
}

STD="${MSVC_STD:-}"
if [ -z "$STD" ] || [ "$STD" = "auto" ]; then
	PROBE="$BUILD_DIR/probe.bat"
	PROBE_OUT="$BUILD_DIR/probe.txt"
	printf '@echo off\r\ncall "%s" >nul\r\ncl 2>&1 | findstr /i "Version"\r\n' "$VCVARS" >"$PROBE"
	cmd //c "$(cygpath -w "$PROBE")" >"$PROBE_OUT" 2>&1 || true
	ver="$(sed -n 's/.*Version \([0-9][0-9]*\)\.\([0-9][0-9]*\).*/\1.\2/p' "$PROBE_OUT" | head -1)"
	if [ -z "$ver" ]; then
		echo "ERROR: no se pudo detectar la version de cl.exe" >&2
		cat "$PROBE_OUT" >&2
		exit 1
	fi
	major="${ver%%.*}"
	minor="${ver##*.}"
	if [ "$major" -gt 19 ] || { [ "$major" -eq 19 ] && [ "$minor" -ge 52 ]; }; then
		STD="c++23"
	else
		STD="c++latest"
	fi
	echo "MSVC detectado: $ver -> /std:$STD"
else
	echo "MSVC: /std:$STD (forzado)"
fi

emit_bat "$STD" >"$BAT"
cmd //c "$(cygpath -w "$BAT")" || true

ok=0
fail=0
skip=0
while read -r ec name; do
	case "$ec" in
		0) ok=$((ok + 1)) ;;
		2) fail=$((fail + 1)) ;;
		*) fail=$((fail + 1)) ;;
	esac
done <"$RESULTS"
echo "MSVC host tests: OK=$ok FALLO=$fail (std=$STD)"
if [ "$fail" -ne 0 ]; then
	exit 1
fi
