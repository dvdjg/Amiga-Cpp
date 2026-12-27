#!/usr/bin/env bash
# L1-010: valida SaveStore real en dh1 (escritura diferida, flush, lectura en arranque y erase).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
DEMO="tests/amiga/l1_backend/010_save_store"
REPORT="$ROOT/out/run/010_save_store/A500_debug/run-report.json"
DH1="$ROOT/out/run/010_save_store/A500_debug/dh1"

if [[ "${1:-}" != "--skip-build" ]]; then
	bash "$ROOT/tools/build/build-demo.sh" "$DEMO" --debug
fi

mkdir -p "$DH1"
rm -f "$DH1/save_l1010.sav" "$DH1/save_l1010.sav.tmp" "$DH1/save_l1010e.sav"

run_phase() {
	local want_detail="$1"
	bash "$ROOT/tools/run/run-demo.sh" "$DEMO" --wait-ms 1000 \
		--screenshot "$ROOT/out/tmp/010_save_store.png" >/dev/null
	node - "$REPORT" "$want_detail" "$DH1/save_l1010.sav" <<'NODE'
const fs = require('node:fs');
const report = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const status = report.finalSideChannel;
const want = Number(process.argv[3]);
const file = process.argv[4];
if (report.status !== 'ok' || status?.state !== 3) {
  console.error('[L1-010] FAIL: la sonda no alcanzo READY.');
  console.error(JSON.stringify({status: report.status, finalSideChannel: status}, null, 2));
  process.exit(1);
}
if (status.detail !== want) {
  console.error(`[L1-010] FAIL: detail=0x${(status.detail ?? 0).toString(16)} esperado=0x${want.toString(16)}.`);
  process.exit(1);
}
const bytes = fs.readFileSync(file);
if (bytes.length < 10 || bytes.subarray(0, 4).toString('ascii') !== 'ESV1') {
  console.error('[L1-010] FAIL: fichero sin cabecera ESV1.');
  process.exit(1);
}
const len = bytes.readUInt16LE(4);
const crc = bytes.readUInt32LE(6);
if (bytes.length !== 10 + len) {
  console.error(`[L1-010] FAIL: tamano=${bytes.length} esperado=${10 + len}.`);
  process.exit(1);
}
let actual = 2166136261 >>> 0;
for (let i = 0; i < len; i++) {
  actual = Math.imul(actual ^ bytes[10 + i], 16777619) >>> 0;
}
if (actual !== crc) {
  console.error(`[L1-010] FAIL: CRC 0x${crc.toString(16)} != 0x${actual.toString(16)}.`);
  process.exit(1);
}
NODE
}

# Fase 1: slot inexistente -> escribir v1 + borrar slot2 + flush (crea el fichero).
run_phase 0x1ff
node - "$DH1/save_l1010.sav" "$DH1/save_l1010e.sav" "$DH1/save_l1010.sav.tmp" <<'NODE'
const fs = require('node:fs');
const [file, erased, temp] = process.argv.slice(2);
if (fs.existsSync(temp)) {
  console.error('[L1-010] FAIL: quedo un temporal tras flush.');
  process.exit(1);
}
if (fs.existsSync(erased)) {
  console.error('[L1-010] FAIL: erase no borro el segundo slot.');
  process.exit(1);
}
if (fs.readFileSync(file).subarray(10).toString('ascii') !== 'L1010-v1') {
  console.error('[L1-010] FAIL: el fichero de fase 1 no contiene v1.');
  process.exit(1);
}
NODE

# Fase 2: proceso nuevo lee v1 de dh1, escribe v2 y sustituye el fichero existente.
run_phase 0x1f
node - "$DH1/save_l1010.sav" "$DH1/save_l1010.sav.tmp" <<'NODE'
const fs = require('node:fs');
const [file, temp] = process.argv.slice(2);
if (fs.existsSync(temp)) {
  console.error('[L1-010] FAIL: quedo un temporal tras reemplazo.');
  process.exit(1);
}
if (fs.readFileSync(file).subarray(10).toString('ascii') !== 'L1010-v2-ok') {
  console.error('[L1-010] FAIL: el fichero de fase 2 no contiene v2.');
  process.exit(1);
}
console.log('[L1-010] OK: SaveStore en dh1: fase 1 v1+erase, fase 2 lectura de v1 y reemplazo por v2.')
NODE
