#!/usr/bin/env node
// Captura dirigida de disparos en 701 (sin tocar GDB durante la captura):
// espera READY, deja que el auto-demo entre en juego, mantiene clic izquierdo (fuego) y
// guarda N frames por el canal lateral (screenshot live). Salida en out/tmp/vision701_shots/sequence.
//
// Requiere out/run/701_pong/<config>/runner.uae y run-report.json frescos (los genera
// analyze-shots.sh con un run-demo previo) y el exe construido.
import { WinUAEConnection } from '../../../../mcp-winuae-emu/dist/winuae-connection.js';
import * as fs from 'node:fs';
import * as path from 'node:path';
import * as net from 'node:net';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const ARGV = process.argv.slice(2);
const arg = (n, d) => { const i = ARGV.indexOf(n); return i >= 0 && i + 1 < ARGV.length ? ARGV[i + 1] : d; };
const CONFIG = arg('--config', 'A500_release');
const FRAMES = Math.max(4, parseInt(arg('--frames', '16'), 10));
const GDB_PORT = parseInt(arg('--gdb-port', process.env.WINUAE_GDB_PORT || '2345'), 10);
const SIDE_PORT = parseInt(arg('--side-port', process.env.WINUAE_SIDE_CHANNEL_PORT || '2346'), 10);
const OUT = path.join(ROOT, 'out/tmp/vision701_shots/sequence');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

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
  for (let i = 0; i < 30; i++) {
    const s = new Side(port);
    try { await s.connect(); return s; } catch (e) { err = e; s.close(); await sleep(150); }
  }
  throw err || new Error('no se pudo conectar al canal lateral');
}

async function main() {
  fs.rmSync(OUT, { recursive: true, force: true });
  fs.mkdirSync(OUT, { recursive: true });
  const runDir = path.join(ROOT, `out/run/701_pong/${CONFIG}`);
  const runnerUae = path.join(runDir, 'runner.uae');
  const reportPath = path.join(runDir, 'run-report.json');
  const statusFile = path.join(runDir, 'dh1', 'eng-run-status.txt');
  if (!fs.existsSync(runnerUae) || !fs.existsSync(reportPath)) {
    throw new Error('faltan runner.uae/run-report.json; ejecuta analyze-shots.sh sin --no-run');
  }
  const report = JSON.parse(fs.readFileSync(reportPath, 'utf8'));
  const statusAddr = report.sideChannel?.runtimeAddress;
  if (!statusAddr) throw new Error('run-report sin runtimeAddress');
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
      } catch { /* emulador arrancando */ }
      await sleep(150);
    }
    if (!ready) throw new Error('701 no llego a READY');
    await side.cmd(`lock acquire directed-shots-${process.pid} assist`);
    lockHeld = true;
    // auto-demo: title 120 frames (~2.4 s) + juego; primero se captura el bolt de la IA
    // (dispara a los ~80 frames de juego) y luego se mantiene clic izquierdo = fuego.
    await sleep(3400);
    const frames = [];
    const capture = async (count) => {
      for (let k = 0; k < count; k++) {
        const i = frames.length;
        const p = path.join(OUT, `frame_${String(i).padStart(3, '0')}.png`);
        fs.rmSync(p, { force: true });
        await side.action(`screenshot ${p.replace(/\\/g, '/')}`);
        const waitDeadline = Date.now() + 2500;
        while (!fs.existsSync(p) && Date.now() < waitDeadline) await sleep(10);
        if (!fs.existsSync(p)) throw new Error(`screenshot ${i} no se escribio`);
        frames.push(p);
        await sleep(25);
      }
    };
    const pre = Math.min(12, Math.max(4, FRAMES - 8));
    await capture(pre);
    await side.action('input mouse button 0 1');
    await capture(FRAMES - pre);
    await side.action('input mouse button 0 0').catch(() => {});
    console.log(`[701 directed shots] ${frames.length} frames -> ${path.relative(ROOT, OUT).replace(/\\/g, '/')}`);
  } finally {
    if (side && lockHeld) await side.cmd(`lock release directed-shots-${process.pid}`).catch(() => {});
    side?.close();
    await conn.disconnect(true).catch(() => {});
  }
}

main().catch((e) => {
  console.error(`[701 directed shots] ${e instanceof Error ? e.message : String(e)}`);
  process.exit(1);
});
