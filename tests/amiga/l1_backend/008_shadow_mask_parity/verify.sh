#!/usr/bin/env bash
# Build + run the shadow-mask Blitter/CPU parity probe in WinUAE.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
DEMO="tests/amiga/l1_backend/008_shadow_mask_parity"
REPORT="$ROOT/out/run/008_shadow_mask_parity/A500_debug/run-report.json"

if [[ "${1:-}" != "--skip-build" ]]; then
	bash "$ROOT/tools/build/build-demo.sh" "$DEMO" --debug
fi
bash "$ROOT/tools/run/run-demo.sh" "$DEMO" --wait-ms 1000 \
	--screenshot "$ROOT/out/tmp/008_shadow_mask_parity.png"

node - "$REPORT" <<'NODE'
const fs = require('node:fs');
const report = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const status = report.finalSideChannel;
const detail = status?.detail ?? -1;
const want = 0x1f;
if (report.status !== 'ok' || status?.state !== 3 || detail !== want) {
  console.error('[L1-008] FAIL: se esperaba READY/detail=0x1f (Blitter alineado vs CPU, CPU desplazado vs oráculo y rechazo de src_x no alineado).');
  console.error(JSON.stringify({status: report.status, finalSideChannel: status}, null, 2));
  process.exit(1);
}
console.log('[L1-008] OK: paint alineado coincide con paint_cpu; paint_cpu con shift coincide con el oráculo; paint rechaza src_x no alineado.');
NODE
