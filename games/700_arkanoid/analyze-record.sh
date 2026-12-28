#!/usr/bin/env bash
# Gate de regresion del flujo de record de 700: puntuar -> Escape (request_stop) ->
# flush_saves() -> dh1/save_record.sav -> relectura y lectura por pixeles de HI + 6 digitos.
#
# Uso:
#   bash games/700_arkanoid/analyze-record.sh [--config A500_release] [--wait-ms 15000] [--no-build]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CONFIG="A500_release"
WAIT_MS=15000
NO_BUILD=0

while [ "$#" -gt 0 ]; do
	case "$1" in
		--config) CONFIG="${2:-}"; shift 2 ;;
		--wait-ms) WAIT_MS="${2:-}"; shift 2 ;;
		--no-build) NO_BUILD=1; shift ;;
		-h|--help)
			sed -n '2,7p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
			exit 0
			;;
		*) echo "[analyze-record] argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

EXE="out/demos/700_arkanoid/$CONFIG/700_arkanoid.$CONFIG.exe"
if [ ! -f "$EXE" ]; then
	if [ "$NO_BUILD" -eq 1 ]; then
		echo "[analyze-record] falta $EXE (--no-build)" >&2
		exit 1
	fi
	case "$CONFIG" in
		A500_release) bash tools/build/build-demo.sh games/700_arkanoid --release ;;
		A500_debug) bash tools/build/build-demo.sh games/700_arkanoid --debug ;;
		*) echo "[analyze-record] config no soportada para build automatico: $CONFIG" >&2; exit 2 ;;
	esac
fi

# Refresca run-report.json y runner.uae para la config; record_flow copia el exe y lanza WinUAE.
bash tools/run/run-demo.sh games/700_arkanoid --config "$CONFIG" --wait-ms 1500 \
	--screenshot out/tmp/700_record_boot.png >/dev/null
node games/700_arkanoid/src/record_flow.mjs --config "$CONFIG" --wait-ms "$WAIT_MS"
