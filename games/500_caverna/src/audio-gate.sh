#!/usr/bin/env bash
# Gate de audio de juego (J2) de 500 Caverna.
# Compila el modo determinista (auto-fire + respawn corto) con el audio por defecto
# (musica P61 + SFX del manifiesto + mixer) y exige READY con detalle 0xca000002: el
# juego solo lo marca si la musica esta sonando, el contador de interrupciones del
# mixer avanzo y al menos dos SFX fueron aceptados por `app.play_sfx(name)` (politica
# del GameAudio). `-DCAVERNA_NO_AUDIO=1` desactiva el audio en el build por defecto.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
export EXTRA_DEFINES="-DCAVERNA_AUDIO_GATE=1 -DCAVERNA_STRESS=1"
bash tools/build/build-demo.sh games/500_caverna --release
bash tools/run/run-demo.sh games/500_caverna \
  --config A500_caverna_audio_gate1dcaverna_stress1_release \
  --wait-ms 8000 --expect-detail 0xca000002
