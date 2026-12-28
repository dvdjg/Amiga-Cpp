#!/usr/bin/env node
// Captura una secuencia limpia por el canal lateral (screenshot live), sin el fallback de
// monitor GDB (que devuelve frames parciales). Espera READY, deja pasar `--settle-ms`, toma
// `--frames` capturas separadas `--interval-ms` y valida que cada PNG no este vacio.
//
// Uso: node tools/run/live-capture.mjs <demo|ruta> --config A500_release --out <dir>
//          [--wait-ms 1200] [--settle-ms 3600] [--frames 6] [--interval-ms 120]
//          [--gdb-port 2345] [--side-port 2346] [--min-colors 4]
import { WinUAEConnection } from '../../../mcp-winuae-emu/dist/winuae-connection.js';
import { readPng } from '../../dist/tools/lib/image.js';
import * as fs from 'node:fs';
import * as path from 'node:path';
import * as net from 'node:net';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const ARGV = process.argv.slice(2);
const arg = (n, d) => { const i = ARGV.indexOf(n); return i >= 0 && i + 1 < ARGV.length ? ARGV[i + 1] : d; };
const has = (n) => ARGV.includes(n);
const targetArg = ARGV[0] && !ARGV[0].startsWith('--') ? ARGV[0] : '';
if (!targetArg) {
  console.error('Uso: node tools/run/live-capture.mjs <demo|ruta> --out <dir> ...');
  process.exit(2);
}
const CONFIG = arg('--config', 'A500_release');
const OUT = path.resolve(arg('--out', path.join(ROOT, 'out/tmp/live_sequence')));
const FRAMES = Math.max(2, parseInt(arg('--frames', '6'), 10));
const INTERVAL_MS = Math.max(0, parseInt(arg('--interval-ms', '120'), 10));
const SETTLE_MS = Math.max(0, parseInt(arg('--settle-ms', '3600'), 10));
const WAIT_MS = Math.max(200, parseInt(arg('--wait-ms', '1200'), 10));
const GDB_PORT = parseInt(arg('--gdb-port', process.env.WINUAE_GDB_PORT || '2345'), 10);
const SIDE_PORT = parseInt(arg('--side-port', process.env.WINUAE_SIDE_CHANNEL_PORT || '2346'), 10);
const MIN_COLORS = Math.max(2, parseInt(arg('--min-colors', '4'), 10));
const NO_PREPARE = has('--no-prepare');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

function resolveBash() {
  if (process.env.BASH) return process.env.BASH;
  if (process.platform === 'win32') {
    const git = 'C:\\Program Files\\Git\\bin\\bash.exe';
    if (fs.existsSync(git)) return git;
  }
  return 'bash';
}
function demoIdFor(targetRel) {
  const rel = targetRel.replace(/\\/g, '/');
  if (rel.startsWith('demos/features/')) return rel.slice('demos/features/'.length).replace(/\//g, '_');
  return path.basename(rel);
}

class Side {
  constructor(port) { this.port = port; this.pending = ''; this.buf = []; this.waiters = []; }
  async connect() {
    this.socket = net.createConnection({ host: '127.0.0.1', port: this.port });
    this.socket.setEncoding('utf8');
    this.socket.on('data', (ch) => {
      this.pending += ch;
      for (;;) {
        const i = this.pending.indexOf('\n');
        if (i < 0) break;
        const line = this.pending.slice(0, i).trim();
        this.pending = this.pending.slice(i + 1);
        const w = this.waiters.shift();
        if (w) w(line); else this.buf.push(line);
      }
    });
    await new Promise((res, rej) => {
      this.socket.once('connect', res);
      this.socket.once('error', rej);
      setTimeout(() => rej(new Error('timeout conectando canal lateral')), 5000);
    });
    await this.readLine();
  }
  readLine(timeoutMs = 4000) {
    if (this.buf.length) return Promise.resolve(this.buf.shift());
    return new Promise((res, rej) => {
      const t = setTimeout(() => rej(new Error('timeout canal lateral')), timeoutMs);
      this.waiters.push((l) => { clearTimeout(t); res(l); });
    });
  }
  async cmd(command, timeoutMs = 4000) {
    this.socket.write(`${command}\n`);
    const line = await this.readLine(timeoutMs);
    const rep = JSON.parse(line);
    if (rep.ok === false) throw new Error(`'${command}': ${rep.error || line}`);
    return rep;
  }
  async action(command, timeoutMs = 6000) {
    const q = await this.cmd(command, timeoutMs);
    if (!q.id) return q;
    const deadline = Date.now() + timeoutMs;
    while (Date.now() < deadline) {
      const st = await this.cmd(`action status ${q.id}`, 3000);
      if (st.done && st.result) return st.result;
      await sleep(2);
    }
    throw new Error(`accion '${command}' sin terminar`);
  }
  close() { this.socket?.end(); }
}

async function connectSide(port) {
  let err = null;
  for (let i = 0; i < 40; i++) {
    const s = new Side(port);
    try { await s.connect(); return s; } catch (e) { err = e; s.close(); await sleep(150); }
  }
  throw err || new Error('no se pudo conectar al canal lateral');
}

function prepareRunner(targetRel, demoId) {
  const bash = resolveBash();
  const tmp = path.join(ROOT, 'out/tmp/live_prepare.png');
  const r = spawnSync(bash, ['tools/run/run-demo.sh', targetRel, '--config', CONFIG,
    '--wait-ms', String(WAIT_MS), '--settle-ms', '100', '--screenshot', tmp], {
    cwd: ROOT, encoding: 'utf8',
  });
  if (r.status !== 0) {
    throw new Error(`preparacion run-demo fallo (${r.status}): ${(r.stderr || r.stdout || '').slice(-500)}`);
  }
  const rep = path.join(ROOT, `out/run/${demoId}/${CONFIG}/run-report.json`);
  if (!fs.existsSync(rep)) throw new Error(`falta ${rep}`);
}

async function main() {
  const targetRel = targetArg.replace(/\\/g, '/').replace(/\/$/, '');
  const demoId = demoIdFor(targetRel);
  const runDir = path.join(ROOT, `out/run/${demoId}/${CONFIG}`);
  const exe = path.join(ROOT, `out/demos/${demoId}/${CONFIG}/${demoId}.${CONFIG}.exe`);
  const runnerUae = path.join(runDir, 'runner.uae');
  const reportPath = path.join(runDir, 'run-report.json');
  if (!fs.existsSync(exe)) throw new Error(`falta ${exe}; compila primero`);
  if (!NO_PREPARE && (!fs.existsSync(runnerUae) || !fs.existsSync(reportPath) ||
      fs.statSync(reportPath).mtimeMs < fs.statSync(exe).mtimeMs)) {
    console.log(`[live-capture] preparando runner para ${demoId}/${CONFIG}`);
    prepareRunner(targetRel, demoId);
  }
  fs.copyFileSync(exe, path.join(runDir, 'dh1', 'a.exe'));
  const report = JSON.parse(fs.readFileSync(reportPath, 'utf8'));
  const statusAddr = report.sideChannel?.runtimeAddress;
  if (!statusAddr) throw new Error('run-report sin runtimeAddress');
  fs.rmSync(OUT, { recursive: true, force: true });
  fs.mkdirSync(OUT, { recursive: true });
  process.env.WINUAE_GDB_PORT = String(GDB_PORT);
  process.env.WINUAE_SIDE_CHANNEL_PORT = String(SIDE_PORT);
  const conn = new WinUAEConnection({
    winuaePath: path.resolve(ROOT, '../WinUAE-DBG/bin').replace(/\\/g, '/'),
    configFile: runnerUae.replace(/\\/g, '/'),
    gdbPort: GDB_PORT,
  });
  let side = null;
  let lockHeld = false;
  try {
    await conn.connect({ forceBreak: false, initializeStopped: true });
    await conn.getProtocol().continue();
    side = await connectSide(SIDE_PORT);
    let ready = false;
    const deadline = Date.now() + 20000;
    while (Date.now() < deadline) {
      try {
        const st = await side.cmd(`runstatus 0x${statusAddr.toString(16)}`, 2000);
        if (st.magic === '0x454e4752' && st.state === 3) { ready = true; break; }
      } catch { /* arrancando */ }
      await sleep(150);
    }
    if (!ready) throw new Error('la app no llego a READY');
    await side.cmd(`lock acquire live-capture-${process.pid} assist`);
    lockHeld = true;
    await sleep(SETTLE_MS);
    const reportFrames = [];
    for (let i = 0; i < FRAMES; i++) {
      const p = path.join(OUT, `frame_${String(i).padStart(3, '0')}.png`);
      fs.rmSync(p, { force: true });
      await side.action(`screenshot ${p.replace(/\\/g, '/')}`);
      const waitDeadline = Date.now() + 2500;
      while (!fs.existsSync(p) && Date.now() < waitDeadline) await sleep(10);
      if (!fs.existsSync(p)) throw new Error(`screenshot ${i} no se escribio`);
      reportFrames.push(p);
      if (i + 1 < FRAMES) await sleep(INTERVAL_MS);
    }
    const stats = [];
    let lastDims = null;
    for (const p of reportFrames) {
      const img = readPng(p);
      const colors = new Set();
      let nonBg = 0;
      for (let y = 0; y < img.height; y += 4) {
        for (let x = 0; x < img.width; x += 4) {
          const k = (y * img.width + x) * 4;
          const c = `${img.data[k]},${img.data[k + 1]},${img.data[k + 2]}`;
          colors.add(c);
          if (img.data[k] + img.data[k + 1] + img.data[k + 2] > 24) ++nonBg;
        }
      }
      if (lastDims === null) lastDims = `${img.width}x${img.height}`;
      stats.push({ file: path.basename(p), width: img.width, height: img.height, colors: colors.size, nonBg });
      if (`${img.width}x${img.height}` !== lastDims) throw new Error('frames con dimensiones distintas');
      if (colors.size < MIN_COLORS) throw new Error(`frame ${path.basename(p)} casi vacio (${colors.size} colores)`);
    }
    fs.writeFileSync(path.join(OUT, 'capture.json'), JSON.stringify({
      target: targetRel, config: CONFIG, frames: FRAMES, interval_ms: INTERVAL_MS,
      settle_ms: SETTLE_MS, stats,
    }, null, 2) + '\n');
    console.log(`[live-capture] ${FRAMES} frames live -> ${path.relative(ROOT, OUT).replace(/\\/g, '/')}`);
  } finally {
    if (side && lockHeld) await side.cmd(`lock release live-capture-${process.pid}`).catch(() => {});
    side?.close();
    await conn.disconnect(true).catch(() => {});
  }
}

main().catch((e) => {
  console.error(`[live-capture] ${e instanceof Error ? e.message : String(e)}`);
  process.exit(1);
});
