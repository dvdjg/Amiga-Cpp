#!/usr/bin/env node
// Captura dirigida de 700_arkanoid (F6 del ROADMAP_DISPLAY_PORTABLE): controla la pala por
// raton emulado leyendo el framebuffer real (canal lateral) y guarda una secuencia + analisis.
//
// Uso:
//   node games/700_arkanoid/src/directed_capture.mjs --goal powerup|level|wall|start [--side left|right]
//        [--timeout-s 120] [--config A500_release] [--port 2455] [--gdb-port 2395]
// Salidas en out/tmp/directed/<goal>[_<side>]/ (frames + analysis.json) y copia canonica en
// out/tmp/vision700_<goal>[_<side>]/sequence/ para `vision-final.mjs`/`scene-regions.mjs`.
// `wall` detecta un rebote en muro lateral (bola cerca de x=16/304, y vuelve hacia dentro) y
// guarda frames antes/despues para comprobar que no se queda pegada al muro.
import { WinUAEConnection } from '../../../../mcp-winuae-emu/dist/winuae-connection.js';
import { sideChannelCommand } from '../../../../mcp-winuae-emu/dist/side-channel.js';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { readPng } from '../../../dist/tools/lib/image.js';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const ARGV = process.argv.slice(2);
const arg = (n, d) => { const i = ARGV.indexOf(n); return i >= 0 && i + 1 < ARGV.length ? ARGV[i + 1] : d; };
const GOAL = arg('--goal', 'powerup');
const SIDE = arg('--side', 'any');
if (!['any', 'left', 'right'].includes(SIDE)) {
  throw new Error('--side debe ser left, right o any');
}
const CONFIG = arg('--config', 'A500_release');
const SIDE_PORT = parseInt(arg('--port', process.env.WINUAE_SIDE_CHANNEL_PORT || '2455'), 10);
const GDB_PORT = parseInt(arg('--gdb-port', process.env.WINUAE_GDB_PORT || '2395'), 10);
const TIMEOUT_S = parseFloat(arg('--timeout-s', GOAL === 'level' ? '240' : GOAL === 'start' ? '60' : '90'));
const BOOT_WAIT_MS = parseInt(arg('--boot-wait-ms', GOAL === 'start' ? '1500' : '12000'), 10);
const DEMO = '700_arkanoid';
const TAG = GOAL === 'wall' && SIDE !== 'any' ? `wall_${SIDE}` : GOAL;
const OUT_DIR = path.join(ROOT, 'out/tmp/directed', TAG);
const VISION_DIR = path.join(ROOT, 'out/tmp', `vision700_${TAG}`);
const SHOT = path.join(OUT_DIR, 'shot.png');

// Paleta del juego (misma que games/700_arkanoid/src/main.cpp kPalette) y bandas de fondo.
const palette = [
  0x012, 0x013, 0x024, 0x035, 0x126, 0x327, 0x567, 0xacf,
  0x421, 0x953, 0xfb6, 0xb21, 0xf64, 0x710, 0xd82, 0xfc5,
  0x940, 0x2a2, 0x6e4, 0x161, 0x068, 0x4cf, 0x034, 0x60d,
  0xb4f, 0x406, 0xa84, 0xfda, 0x730, 0xdc3, 0xf4b, 0xdef,
];
const bgBands = [
  0x112, 0x113, 0x114, 0x114, 0x124, 0x125, 0x125, 0x135,
  0x135, 0x136, 0x236, 0x236, 0x246, 0x246, 0x247, 0x247,
  0x347, 0x246, 0x246, 0x236, 0x235, 0x235, 0x225, 0x225,
  0x224, 0x214, 0x214, 0x124, 0x123, 0x123, 0x113, 0x013,
];
const rgb444 = (v) => [((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17];
const RGB_CAPSULE = rgb444(palette[29]);
const RGB_BALL = rgb444(palette[31]);
const BG_PADDLE = rgb444(bgBands[28]);
const OX = 76, OY = 36, SCALE = 2;
const eq = (c, r, g, b) => c[0] === r && c[1] === g && c[2] === b;

class Side {
  constructor(port) { this.port = port; this.pending = ''; this.buf = []; this.waiters = []; }
  async connect() {
    const net = await import('node:net');
    this.socket = net.createConnection({ host: '127.0.0.1', port: this.port });
    this.socket.setEncoding('utf8');
    this.socket.on('data', (ch) => this.onData(ch));
    await new Promise((res, rej) => {
      this.socket.once('connect', res);
      this.socket.once('error', rej);
      setTimeout(() => rej(new Error('timeout conectando canal lateral')), 4000);
    });
    await this.readLine(); // saludo
  }
  onData(ch) {
    this.pending += ch;
    for (;;) {
      const i = this.pending.indexOf('\n');
      if (i < 0) break;
      const line = this.pending.slice(0, i).trim();
      this.pending = this.pending.slice(i + 1);
      const w = this.waiters.shift();
      if (w) w(line); else this.buf.push(line);
    }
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
  async action(command) {
    const q = await this.cmd(command);
    if (!q.id) return q;
    const deadline = Date.now() + 4000;
    while (Date.now() < deadline) {
      const st = await this.cmd(`action status ${q.id}`, 3000);
      if (st.done && st.result) return st.result;
      await new Promise((r) => setTimeout(r, 2));
    }
    throw new Error(`accion '${command}' sin terminar`);
  }
  close() { this.socket?.end(); }
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

/// Mueve la pala con el joystick virtual del puerto 2 (4 px/frame = 200 px/s) durante `ms`.
/// El canal lateral no expone `input joy` como acción; el comando de monitor GDB sí
/// (`barto_gdbserver.cpp`: `input joy <port> <dir> <1|0>`).
async function joyMove(conn, dir, ms) {
  const p = conn.getProtocol();
  await p.sendMonitorCommand(`input joy 1 ${dir} 1`, 2000);
  await sleep(Math.max(20, Math.min(500, ms)));
  await p.sendMonitorCommand(`input joy 1 ${dir} 0`, 2000);
}

/// Lleva el centro de la pala hacia `target` con pulsos de joystick acotados.
async function steerPaddle(conn, paddle, target) {
  const err = Math.round(target - paddle.center);
  if (Math.abs(err) < 6) return;
  await joyMove(conn, err > 0 ? 'right' : 'left', Math.abs(err) * 1000 / 200);
}

/// Analiza una captura: pala (fila 226), capsula (color 29) y bola (color 31, componente).
function analyze(img) {
  const px = (x, y) => {
    const i = ((OY + y * SCALE) * img.width + (OX + x * SCALE)) * 4;
    return [img.data[i], img.data[i + 1], img.data[i + 2]];
  };
  // Pala: columnas no-fondo en varias filas de la pala (y=225..230), racha contigua mayor.
  const nonBg = new Uint8Array(320);
  for (let x = 12; x < 308; x++) {
    let count = 0;
    let hasCapsule = false;
    for (let y = 225; y <= 230; y++) {
      const c = px(x, y);
      // La columna donde cae la capsula (color 29) no alarga la pala normal a 44+ px.
      if (eq(c, RGB_CAPSULE[0], RGB_CAPSULE[1], RGB_CAPSULE[2])) hasCapsule = true;
      if (!eq(c, BG_PADDLE[0], BG_PADDLE[1], BG_PADDLE[2])) count++;
    }
    if (!hasCapsule && count >= 2) nonBg[x] = 1;
  }
  let paddle = null;
  for (let x = 12; x < 308;) {
    if (!nonBg[x]) { x++; continue; }
    let e = x; while (e + 1 < 308 && nonBg[e + 1]) e++;
    const len = e - x + 1;
    if (len >= 20 && len <= 80 && (!paddle || len > paddle.width)) {
      paddle = { x0: x, x1: e, width: len, center: (x + e) / 2 };
    }
    x = e + 1;
  }
  // Capsula: pixeles del color 29 en el campo (y 24..221).
  let cminx = 999, cmaxx = -1, cminy = 999, cmaxy = -1, ccount = 0;
  for (let y = 24; y < 222; y++) {
    for (let x = 12; x < 308; x++) {
      if (eq(px(x, y), RGB_CAPSULE[0], RGB_CAPSULE[1], RGB_CAPSULE[2])) {
        ccount++;
        if (x < cminx) cminx = x;
        if (x > cmaxx) cmaxx = x;
        if (y < cminy) cminy = y;
        if (y > cmaxy) cmaxy = y;
      }
    }
  }
  let capsule = null;
  if (ccount >= 6 && cmaxx - cminx <= 14 && cmaxy - cminy <= 12) {
    capsule = { x: (cminx + cmaxx) / 2, y: (cminy + cmaxy) / 2, count: ccount };
  }
  // Bola: componente conexa de color 31 en el campo (fuera de la capsula), tamano 3..40.
  const pts = [];
  for (let y = 24; y < 223; y++) {
    for (let x = 12; x < 308; x++) {
      if (eq(px(x, y), RGB_BALL[0], RGB_BALL[1], RGB_BALL[2])) {
        if (capsule && Math.abs(x - capsule.x) <= 9 && Math.abs(y - capsule.y) <= 7) continue;
        pts.push([x, y]);
      }
    }
  }
  const set = new Set(pts.map(([x, y]) => `${x},${y}`));
  const seen = new Set();
  let ball = null;
  for (const [sx, sy] of pts) {
    const k0 = `${sx},${sy}`;
    if (seen.has(k0)) continue;
    const stack = [[sx, sy]];
    seen.add(k0);
    let n = 0, bx = 0, by = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    while (stack.length) {
      const [x, y] = stack.pop();
      n++; bx += x; by += y;
      if (x < minx) minx = x; if (x > maxx) maxx = x;
      if (y < miny) miny = y; if (y > maxy) maxy = y;
      for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const k = `${x + dx},${y + dy}`;
        if (set.has(k) && !seen.has(k)) { seen.add(k); stack.push([x + dx, y + dy]); }
      }
    }
    if (n >= 3 && n <= 48 && maxx - minx <= 12 && maxy - miny <= 12) {
      if (!ball || n > ball.n) ball = { x: bx / n, y: by / n, n };
    }
  }
  return { paddle, capsule, ball };
}

/// Hash de la zona del digito de nivel en el HUD (x 182..194, y 2..14): cambia al subir de nivel.
function hudLevelHash(img) {
  let h = 2166136261;
  for (let y = 2; y < 14; y++) {
    for (let x = 182; x < 194; x++) {
      const i = ((OY + y * SCALE) * img.width + (OX + x * SCALE)) * 4;
      h ^= img.data[i] + (img.data[i + 1] << 4) + (img.data[i + 2] << 8);
      h = Math.imul(h, 16777619) >>> 0;
    }
  }
  return h;
}

/// Lee el dígito LV directamente de los bitplanes (5 planos intercalados por fila) por el
/// canal lateral, sin lanzar una captura PNG que frene el emulador. Devuelve un hash FNV
/// de la zona del dígito de nivel (x 180..194, y 2..13).
async function readLevelStateFast(side) {
  const regs = await side.cmd('mem dff000 292');
  const rb = Buffer.from(regs.data, 'hex');
  const u16 = (off) => (rb[off] << 8) | rb[off + 1];
  const bplcon0 = u16(0x100);
  const planes = (bplcon0 >> 12) & 7;
  if (planes !== 5) return { hash: 0, paddle: false };
  const bpl1 = (((u16(0xe0) << 16) | u16(0xe2)) & 0x0007fffe) >>> 0;
  if (!bpl1) return { hash: 0, paddle: false };
  const rowBytes = 40;
  const len = rowBytes * planes * 14;
  const mem = await side.cmd(`mem ${bpl1.toString(16)} ${len}`);
  const bp = Buffer.from(mem.data, 'hex');
  let h = 2166136261;
  for (let y = 2; y < 14; y++) {
    for (let x = 180; x < 195; x++) {
      let v = 0;
      const byte = x >> 3;
      const bit = 7 - (x & 7);
      for (let p = 0; p < planes; p++) {
        const idx = (y * planes + p) * rowBytes + byte;
        if (idx < bp.length && ((bp[idx] >> bit) & 1)) v |= 1 << p;
      }
      h ^= v;
      h = Math.imul(h, 16777619) >>> 0;
    }
  }
  // Fila 228 de la pala: una racha >= 20 px no-fondo indica que PlayScene está activo.
  const rowAddr = (bpl1 + 228 * planes * rowBytes) >>> 0;
  const prow = Buffer.from((await side.cmd(`mem ${rowAddr.toString(16)} ${planes * rowBytes}`)).data, 'hex');
  let best = 0;
  let run = 0;
  for (let x = 12; x < 308; x++) {
    let v = 0;
    const byte = x >> 3;
    const bit = 7 - (x & 7);
    for (let p = 0; p < planes; p++) {
      const idx = p * rowBytes + byte;
      if (idx < prow.length && ((prow[idx] >> bit) & 1)) v |= 1 << p;
    }
    if (v !== 0) { run++; if (run > best) best = run; } else run = 0;
  }
  return { hash: h, paddle: best >= 20 };
}

async function main() {
  fs.mkdirSync(OUT_DIR, { recursive: true });
  fs.mkdirSync(path.join(VISION_DIR, 'sequence'), { recursive: true });
  process.env.WINUAE_GDB_PORT = String(GDB_PORT);
  process.env.WINUAE_SIDE_CHANNEL_PORT = String(SIDE_PORT);
  const runDir = path.join(ROOT, `out/run/${DEMO}/${CONFIG}`);
  const runnerUae = path.join(runDir, 'runner.uae');
  const builtExe = path.join(ROOT, `out/demos/${DEMO}/${CONFIG}/${DEMO}.${CONFIG}.exe`);
  fs.copyFileSync(builtExe, path.join(runDir, 'dh1', 'a.exe'));
  const report = JSON.parse(fs.readFileSync(path.join(runDir, 'run-report.json'), 'utf8'));
  const statusAddr = report.sideChannel?.runtimeAddress;
  if (!statusAddr) throw new Error('run-report sin runtimeAddress de g_eng_run_status');
  const conn = new WinUAEConnection({
    winuaePath: path.resolve(ROOT, '../WinUAE-DBG/bin').replace(/\\/g, '/'),
    configFile: runnerUae.replace(/\\/g, '/'),
    gdbPort: GDB_PORT,
  });
  const side = new Side(SIDE_PORT);
  let lockHeld = false;
  let exitCode = 1;
  try {
    await conn.connect({ forceBreak: false, initializeStopped: true });
    await conn.getProtocol().continue();
    await sleep(BOOT_WAIT_MS); // arranque de 700 + READY (start necesita ver el título)
    await side.connect();
    const ready = await side.cmd(`runstatus 0x${statusAddr.toString(16)}`);
    if (ready.magic !== '0x454e4752' || ready.state !== 3) {
      throw new Error(`700 no esta READY (state=${ready.state} magic=${ready.magic})`);
    }
    await side.cmd(`lock acquire directed-${process.pid} assist`);
    lockHeld = true;
    // `g_automation_keycode` (bajo `g_automation_keycode` del mapa) permite inyectar una tecla
    // real que `poll_keyboard` convierte en `keys.pending`/`keys.held`; se deriva la dirección
    // runtime con el delta del símbolo de estado conocido (`runtimeAddress - mapa`).
    let keyAddr = 0;
    try {
      const mapText = fs.readFileSync(report.map, 'utf8');
      const sym = (name) => {
        const m = new RegExp(`0x([0-9a-fA-F]+)\\s+${name}\\b`).exec(mapText);
        return m ? parseInt(m[1], 16) : null;
      };
      const linkStatus = sym('g_eng_run_status');
      const linkKey = sym('g_automation_keycode');
      if (linkStatus !== null && linkKey !== null) {
        keyAddr = linkKey + (report.sideChannel.runtimeAddress - linkStatus);
      }
    } catch { keyAddr = 0; }
    // Arranca la partida desde el título. `start` inyecta pulsos de Return por teclado en el
    // bucle al detectar el título para validar `Input::any_pressed` y el fuego con teclado;
    // `wall`/`level` no inyectan input para no desactivar el modo auto.
    if (GOAL === 'powerup') {
      await sleep(900);
      await side.action('input mouse button 0 1');
      await sleep(90);
      await side.action('input mouse button 0 0');
    }
    const t0 = Date.now();
    let frames = 0;
    let capsuleSeen = 0;
    let wideSeen = 0;
    let maxPaddle = 0;
    let baselineHash = null;
    let levelChanged = 0;
    const ring = [];
    const RING = 30;
    const eventFrames = [];
    const observations = [];
    let steerPhase = 0;
    let steerCounter = 0;
    let lvBaseline = null;
    let postLeft = 0;
    let wallBounces = 0;
    let wallHold = 0;
    let lastWallFrame = -100;
    let startClicked = false;
    let startSeen = 0;
    let titleSeen = 0;
    const ballTrail = [];
    while ((Date.now() - t0) / 1000 < TIMEOUT_S) {
      if (GOAL === 'level' && postLeft === 0) {
        // Muestreo ligero (~1,8 s) para no frenar el emulador con capturas continuas.
        await sleep(lvBaseline === null ? 800 : 1800);
      }
      await side.action(`screenshot ${SHOT.replace(/\\/g, '/')}`);
      const img = readPng(SHOT);
      const st = analyze(img);
      frames++;
      const png = fs.readFileSync(SHOT);
      ring.push({ png, st, n: frames });
      if (ring.length > RING) ring.shift();
      if (GOAL === 'start') {
        if (!startClicked) {
          // Título: sin pala todavía. Tras 2 muestras estables, Return (varios pulsos) debe pasar
          // a PlayScene y lanzar la bola; si no hay dirección de teclado, cae al clic de ratón.
          if (!st.paddle) {
            ++titleSeen;
            if (titleSeen >= 2) {
              console.log(`[directed start] título detectado en n=${frames}; pulso Return (teclado)`);
              // Tecla real inyectada en `g_automation_keycode`: `poll_keyboard` la convierte
              // en make (`keys.pending`) y `TitleScene` la consume con `any_pressed()`.
              if (keyAddr !== 0) {
                // Varios pulsos: si el primero cae antes de que el título cumpla
                // `tick > 30`, el flanco se consume sin transición; los siguientes
                // llegan ya con el título armado.
                for (let pulse = 0; pulse < 8; pulse++) {
                  await conn.getProtocol().writeMemory(keyAddr, Buffer.from([0x44]));
                  await sleep(160);
                  await conn.getProtocol().writeMemory(keyAddr, Buffer.from([0xff]));
                  await sleep(120);
                }
              } else {
                await side.action('input mouse button 0 1');
                await sleep(90);
                await side.action('input mouse button 0 0');
              }
              startClicked = true;
            }
          }
          continue;
        }
        // Juego activo: guardar frames hasta ver la pala 8 muestras y movimiento de bola.
        eventFrames.push({ png, st, n: frames });
        if (eventFrames.length > 24) eventFrames.shift();
        if (st.paddle) {
          ++startSeen;
          if (startSeen >= 8) break;
        }
        continue;
      }
      if (GOAL === 'level') {
        const h = hudLevelHash(img);
        if (lvBaseline === null) {
          if (!st.paddle) continue;
          lvBaseline = h;
          baselineHash = h;
          eventFrames.push({ png, st, n: frames });
          if (eventFrames.length > 8) eventFrames.shift();
          console.log(`[directed level] baseline LV en n=${frames} hash=${h.toString(16)}`);
          continue;
        }
        if (postLeft === 0 && !(st.paddle && h !== lvBaseline)) {
          eventFrames.push({ png, st, n: frames });
          if (eventFrames.length > 8) eventFrames.shift();
          continue;
        }
        if (postLeft === 0) {
          postLeft = 8;
          console.log(`[directed level] cambio de HUD LV detectado en n=${frames} (hash ${lvBaseline.toString(16)} -> ${h.toString(16)})`);
        }
        eventFrames.push({ png, st, n: frames });
        if (eventFrames.length > 20) eventFrames.shift();
        postLeft--;
        levelChanged++;
        if (postLeft === 0) break;
        continue;
      }
      if (GOAL === 'wall') {
        if (wallHold > 0) {
          eventFrames.push({ png, st, n: frames });
          if (eventFrames.length > 14) eventFrames.shift();
          if (--wallHold === 0) break;
          continue;
        }
        // La bola alterna dos frames de paleta y el detector solo ve el núcleo color 31 en
        // uno de ellos: se conservan las últimas posiciones detectadas aunque falte alguna
        // captura intermedia. La ventana de 6 muestras cubre ~1,5 s a ~9 capturas/s.
        if (st.ball && st.ball.y > 28 && st.ball.y < 216) {
          ballTrail.push({ n: frames, x: st.ball.x, y: st.ball.y });
          if (ballTrail.length > 6) ballTrail.shift();
        }
        if (ballTrail.length >= 4 && frames - lastWallFrame > 10) {
          const p0 = ballTrail[ballTrail.length - 4];
          const p1 = ballTrail[ballTrail.length - 3];
          const p2 = ballTrail[ballTrail.length - 2];
          const p3 = ballTrail[ballTrail.length - 1];
          const leftBounce = SIDE !== 'right' && p2.x <= 30 && p3.x >= p2.x + 2 && p1.x >= p2.x && p0.x >= p1.x - 2;
          const rightBounce = SIDE !== 'left' && p2.x >= 290 && p3.x <= p2.x - 2 && p1.x <= p2.x && p0.x <= p1.x + 2;
          if (leftBounce || rightBounce) {
            ++wallBounces;
            lastWallFrame = frames;
            wallHold = 4;
            console.log(`[directed wall] rebote ${leftBounce ? 'izquierdo' : 'derecho'} n=${frames} ` +
              `x=${p0.x.toFixed(0)}->${p1.x.toFixed(0)}->${p2.x.toFixed(0)}->${p3.x.toFixed(0)} ` +
              `y=${p2.y.toFixed(0)}`);
            eventFrames.length = 0;
            for (const r of ring.slice(-10)) eventFrames.push(r);
            ballTrail.length = 0;
            continue;
          }
        }
      }
      const isWide = !!(st.paddle && st.paddle.width >= 46 && !st.capsule);
      if (GOAL === 'powerup' && (st.capsule || isWide)) {
        eventFrames.push({ png, st, n: frames });
        if (eventFrames.length > 60) eventFrames.shift();
        if (frames % 2 === 0 || isWide) {
          observations.push({
            n: frames,
            capsule: st.capsule ? [Number(st.capsule.x.toFixed(1)), Number(st.capsule.y.toFixed(1))] : null,
            paddle: st.paddle ? [Math.round(st.paddle.center), st.paddle.width] : null,
            ball: st.ball ? [Math.round(st.ball.x), Math.round(st.ball.y)] : null,
            wide: isWide,
          });
        }
      }
      if (st.paddle) maxPaddle = Math.max(maxPaddle, st.paddle.width);
      if (st.capsule) capsuleSeen++;
      if (isWide) wideSeen++;
      if (frames % 40 === 0) {
        const s = st;
        console.log(
          `[directed ${GOAL}] n=${frames} paddle=${s.paddle ? s.paddle.width + '@' + s.paddle.center.toFixed(0) : '-'} ` +
          `ball=${s.ball ? s.ball.x.toFixed(0) + ',' + s.ball.y.toFixed(0) : '-'} ` +
          `capsule=${s.capsule ? s.capsule.x.toFixed(0) + ',' + s.capsule.y.toFixed(0) : '-'} ` +
          `wide=${wideSeen} max=${maxPaddle}`,
        );
      }
      if (GOAL === 'powerup') {
        if (wideSeen >= 8) break; // pala ancha observada estable
        if (!st.paddle && !st.ball) { // titulo/game over: pulsar fuego suave
          await side.action('input mouse button 0 1');
          await sleep(60);
          await side.action('input mouse button 0 0');
          await sleep(600);
          continue;
        }
        // Modo pasivo: el modo auto del juego lleva la pala tras la bola. Solo intervenimos
        // si la capsula cae fuera de la ventana de recogida (|err| > 12 px) y ya no da tiempo
        // a esperar: asi el auto sigue activo casi toda la caida y la bola no se pierde por
        // culpa de desactivarlo demasiado pronto (la pala mide 32 y la capsula 12).
        if (st.capsule && st.paddle) {
          const err = st.capsule.x - st.paddle.center;
          if (Math.abs(err) > 12) {
            const moveMs = Math.abs(err) * 1000 / 200; // joystick: 4 px/frame = 200 px/s
            const fallMs = Math.max(0, 224 - st.capsule.y) * 1000 / 75; // capsula: 1,5 px/frame
            if (moveMs + 150 >= fallMs) await steerPaddle(conn, st.paddle, st.capsule.x);
          }
        }
      } else {
        // Modo auto del juego: no inyectar entrada (el auto se activa a los 200 frames sin
        // input y juega/rompe ladrillos solo).
      }
      if (GOAL === 'powerup' && st.paddle && st.paddle.width >= 46 && !st.capsule) {
        // muestra extra para que el ultimo frame sea pala ancha estable
        await side.action(`screenshot ${SHOT.replace(/\\/g, '/')}`);
      }
    }
    let ok = GOAL === 'powerup' ? wideSeen >= 8 : GOAL === 'wall' ? wallBounces >= 1 : GOAL === 'start' ? startSeen >= 4 : levelChanged >= 4;
    console.log(`[directed ${GOAL}] fin: frames=${frames} capsuleSeen=${capsuleSeen} wideSeen=${wideSeen} maxPaddle=${maxPaddle} levelChanged=${levelChanged} wallBounces=${wallBounces} startSeen=${startSeen} ok=${ok}`);
    // Selecciona hasta 8 frames: si hubo evento (capsula/pala ancha), de esos frames;
    // si no, del anillo final.
    const pool = eventFrames.length >= 4 ? eventFrames : ring;
    const sel = [];
    const n = Math.min(pool.length, 8);
    for (let i = 0; i < n; i++) {
      const idx = Math.min(pool.length - 1, Math.floor((i * (pool.length - 1)) / Math.max(1, n - 1)));
      sel.push(pool[idx]);
    }
    const meta = { goal: GOAL, side: SIDE, frames, capsuleSeen, wideSeen, maxPaddle, levelChanged, wallBounces, startSeen, ok, observations: observations.slice(0, 120), selected: sel.map((r) => ({ n: r.n, paddle: r.st.paddle, capsule: r.st.capsule, ball: r.st.ball })) };
    fs.writeFileSync(path.join(OUT_DIR, 'analysis.json'), JSON.stringify(meta, null, 2), 'utf8');
    sel.forEach((r, i) => {
      const name = `frame_${String(i).padStart(3, '0')}.png`;
      fs.writeFileSync(path.join(OUT_DIR, name), r.png);
      fs.writeFileSync(path.join(VISION_DIR, 'sequence', name), r.png);
    });
    console.log(`[directed ${GOAL}] ${sel.length} frames -> ${path.join(OUT_DIR, 'frame_000.png')} y ${VISION_DIR}`);
    // Auditoría dinámica genérica sobre la secuencia dirigida (seguimiento cuantitativo + VLM local).
    const dynFile = GOAL === 'wall' ? 'vision-dynamics-wall.json'
      : GOAL === 'level' ? 'vision-dynamics-level.json'
      : GOAL === 'start' ? 'vision-dynamics-start.json' : 'vision-dynamics-powerup.json';
    const dynPath = path.join(ROOT, 'games/700_arkanoid', dynFile);
    if (fs.existsSync(dynPath)) {
      const audit = spawnSync(process.execPath, [
        'tools/analyze/motion-audit.mjs', path.relative(ROOT, path.join(VISION_DIR, 'sequence')).replace(/\\/g, '/'),
        '--spec', path.relative(ROOT, dynPath).replace(/\\/g, '/'), '--out-dir', OUT_DIR,
        '--ollama', '--require-vlm',
      ], { cwd: ROOT, encoding: 'utf8' });
      const lines = (audit.stdout || '').trim().split(/\r?\n/).filter(Boolean);
      for (const l of lines.slice(-4)) console.log(l);
      meta.dynamics = { ok: audit.status === 0, spec: dynFile, audit: lines.slice(-4) };
      fs.writeFileSync(path.join(OUT_DIR, 'analysis.json'), JSON.stringify(meta, null, 2), 'utf8');
      if (audit.status !== 0) {
        console.error(`[directed ${GOAL}] falló motion-audit (${dynFile})`);
        meta.ok = false;
        ok = false;
        exitCode = 1;
      } else {
        exitCode = ok ? 0 : 1;
      }
      fs.writeFileSync(path.join(OUT_DIR, 'analysis.json'), JSON.stringify(meta, null, 2), 'utf8');
    } else {
      exitCode = ok ? 0 : 1;
    }
  } finally {
    if (lockHeld) await side.cmd(`lock release directed-${process.pid}`).catch(() => {});
    side.close();
    await conn.disconnect(true).catch(() => {});
  }
  process.exit(exitCode);
}

main().catch((e) => {
  console.error(`[directed] ${e instanceof Error ? e.message : String(e)}`);
  process.exit(1);
});
