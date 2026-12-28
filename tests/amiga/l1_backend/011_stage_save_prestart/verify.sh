#!/usr/bin/env bash
# L1-011: run_stage_game en Amiga con prestart(auto&), StageApp::save() y flush_saves() real.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
DEMO="tests/amiga/l1_backend/011_stage_save_prestart"
REPORT="$ROOT/out/run/011_stage_save_prestart/A500_debug/run-report.json"
DH1="$ROOT/out/run/011_stage_save_prestart/A500_debug/dh1"
SAVE="$DH1/save_stage.sav"
SAVE_TMP="$SAVE.tmp"

if [[ "${1:-}" != "--skip-build" ]]; then
	bash "$ROOT/tools/build/build-demo.sh" "$DEMO" --debug
fi

mkdir -p "$DH1"
rm -rf "$SAVE_TMP" "$DH1/save_stage_tmp.sav" "$DH1/save_stage_tmp.sav.tmp" "$DH1/winuae-mcp"
rm -f "$SAVE"

run_phase() {
	bash "$ROOT/tools/run/run-demo.sh" "$DEMO" --wait-ms 1000 \
		--screenshot "$ROOT/out/tmp/011_stage_save_prestart.png" >/dev/null
	node - "$REPORT" <<'NODE'
const fs = require('node:fs');
const report = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const status = report.finalSideChannel;
if (report.status !== 'ok' || status?.state !== 3 || status?.detail !== 0x7f) {
  console.error('[L1-011] FAIL: se esperaba READY/detail=0x7f.');
  console.error(JSON.stringify({status: report.status, finalSideChannel: status}, null, 2));
  process.exit(1);
}
NODE
}

check_payload() {
	local want="$1"
	node - "$SAVE" "$want" "$SAVE_TMP" "$DH1/save_stage_tmp.sav" <<'NODE'
const fs = require('node:fs');
const [file, want, temp, erased] = process.argv.slice(2);
if (fs.existsSync(temp)) {
  console.error('[L1-011] FAIL: quedo un temporal tras flush_saves().');
  process.exit(1);
}
if (fs.existsSync(erased)) {
  console.error('[L1-011] FAIL: erase no borro stage_tmp.');
  process.exit(1);
}
if (!fs.existsSync(file)) {
  console.error('[L1-011] FAIL: flush_saves() no creo save_stage.sav.');
  process.exit(1);
}
const b = fs.readFileSync(file);
if (b.length < 10 || b.subarray(0, 4).toString('ascii') !== 'ESV1') {
  console.error('[L1-011] FAIL: cabecera ESV1 ausente.');
  process.exit(1);
}
const len = b.readUInt16LE(4);
const crc = b.readUInt32LE(6);
if (b.length !== 10 + len) {
  console.error(`[L1-011] FAIL: tamano=${b.length} esperado=${10 + len}.`);
  process.exit(1);
}
let actual = 2166136261 >>> 0;
for (let i = 0; i < len; i++) actual = Math.imul(actual ^ b[10 + i], 16777619) >>> 0;
if (actual !== crc) {
  console.error(`[L1-011] FAIL: CRC 0x${crc.toString(16)} != 0x${actual.toString(16)}.`);
  process.exit(1);
}
if (b.subarray(10).toString('ascii') !== want) {
  console.error(`[L1-011] FAIL: payload='${b.subarray(10).toString('ascii')}' esperado='${want}'.`);
  process.exit(1);
}
NODE
}

# Fase 1: sin fichero -> prestart escribe v1 y erase temporal -> request_stop -> flush_saves().
run_phase
check_payload 'stage-v1'

# Fase 2: proceso nuevo lee v1 en prestart, escribe v2 -> request_stop -> flush_saves() reemplaza.
run_phase
check_payload 'stage-v2-ok'
echo '[L1-011] OK: run_stage_game prestart+StageApp::save, request_stop y flush_saves en dh1 (v1 y v2).'
