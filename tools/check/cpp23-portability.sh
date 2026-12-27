#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Prueba de compilacion C++23 ESTRICTA del subconjunto logico del engine
# (eng/core, eng/ai/planning, eng/ai/navigation, eng/rpg, eng/sim/world y
# eng/adv/navigation). No usa el toolchain Amiga ni WinUAE: solo el compilador
# del host.
#
# Usa `-std=c++23 -pedantic-errors` (no `gnu++23`) para detectar extensiones
# GNU/Clang sin guardar. Si `clang++` esta en PATH lo ejecuta tambien.
#
# El engine requiere C++23 (`if consteval`, `consteval`...): una compilacion
# `-std=c++20` falla en `core/math/fixed.hpp` y no es un objetivo soportado.
#
# Uso:
#   bash tools/check/cpp23-portability.sh
#   CXX=g++ bash tools/check/cpp23-portability.sh
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

SRC="tests/host/core/544_cpp23_portability/src/main.cpp"
FLAGS=(-std=c++23 -pedantic-errors -Iengine/include -fsyntax-only)

run_cxx() {
	local cxx="$1"
	echo "==> $cxx ${FLAGS[*]} $SRC"
	"$cxx" "${FLAGS[@]}" "$SRC"
}

if ! command -v "${CXX:-g++}" >/dev/null 2>&1; then
	echo "ERROR: no se encontro el compilador '${CXX:-g++}'." >&2
	exit 1
fi
run_cxx "${CXX:-g++}"

if [ "${CXX:-g++}" != "clang++" ] && command -v clang++ >/dev/null 2>&1; then
	run_cxx clang++
else
	echo "(clang++ no disponible en PATH; se omite esa pasada)"
fi

echo "[cpp23-portability] OK: subconjunto logico compila en C++23 estricto."
