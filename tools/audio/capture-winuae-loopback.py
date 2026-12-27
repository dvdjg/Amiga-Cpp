#!/usr/bin/env python3
"""Captura el audio de salida de WinUAE (loopback WASAPI del altavoz por defecto) a WAV.

Uso típico desde la raíz del repo (Windows + paquete `soundcard`):
  python tools/audio/capture-winuae-loopback.py --out out/tmp/captura.wav --seconds 30 -- \
    node tools/debug/measure-fps.mjs 700_arkanoid A500_release --duration-ms 12000

Graba en PCM 16 bits estéreo a 48 kHz. Si se pasa un comando tras `--`, lo lanza mientras
graba y para cuando el comando termina (o al agotar `--seconds`). El WAV resultante se analiza
con `tools/audio/analyze-waveform.py`.
"""
import argparse
import subprocess
import sys
import time
import wave

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description='Captura por loopback la salida de audio del emulador')
    ap.add_argument('--out', required=True, help='WAV de salida (PCM 16 bits, 48 kHz, estéreo)')
    ap.add_argument('--seconds', type=float, default=30.0, help='duración máxima de la captura')
    ap.add_argument('--rate', type=int, default=48000, help='frecuencia de muestreo')
    ap.add_argument('--tail-ms', type=float, default=250.0, help='cola tras terminar el comando')
    ap.add_argument('cmd', nargs=argparse.REMAINDER,
                    help='comando a lanzar tras `--` (sin él graba --seconds y sale)')
    args = ap.parse_args()

    cmd = args.cmd
    if cmd and cmd[0] == '--':
        cmd = cmd[1:]

    try:
        import soundcard as sc
    except ImportError:
        print('ERROR: falta el paquete Python soundcard (pip install soundcard)', file=sys.stderr)
        return 2

    try:
        speaker = sc.default_speaker()
        mic = sc.get_microphone(id=str(speaker.name), include_loopback=True)
    except Exception as exc:  # noqa: BLE001 - diagnóstico de dispositivo
        print(f'ERROR: no hay dispositivo de loopback para el altavoz por defecto: {exc}', file=sys.stderr)
        return 2

    proc = None
    chunks = []
    started = time.monotonic()
    tail_deadline = None
    max_frames = int(args.rate * args.seconds)
    chunk_frames = args.rate // 20  # bloques de 50 ms
    recording = False
    peak = 0.0
    with mic.recorder(samplerate=args.rate, channels=2) as rec:
        if cmd:
            print(f'[capture] lanzando: {" ".join(cmd)}')
            proc = subprocess.Popen(cmd)
        recording = True
        frames = 0
        while recording and frames < max_frames:
            block = rec.record(numframes=chunk_frames)
            chunks.append(block)
            frames += len(block)
            if len(block):
                peak = max(peak, float(np.abs(block).max()))
            if proc is not None:
                rc = proc.poll()
                if rc is not None:
                    if tail_deadline is None:
                        tail_deadline = time.monotonic() + args.tail_ms / 1000.0
                    elif time.monotonic() >= tail_deadline:
                        recording = False
            if time.monotonic() - started >= args.seconds:
                recording = False

    if proc is not None and proc.poll() is None:
        print('[capture] el comando no terminó a tiempo; terminándolo')
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()

    if not chunks:
        print('ERROR: no se grabó audio', file=sys.stderr)
        return 1
    audio = np.concatenate(chunks, axis=0)
    pcm = np.clip(audio * 32767.0, -32768, 32767).astype('<i2')
    with wave.open(args.out, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(args.rate)
        w.writeframes(pcm.tobytes())
    rms = float(np.sqrt((audio.astype(np.float64) ** 2).mean())) if audio.size else 0.0
    print(f'[capture] {args.out}: {len(audio)} frames a {args.rate} Hz '
          f'({len(audio) / args.rate:.2f} s) peak={peak:.4f} rms={rms:.4f}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
