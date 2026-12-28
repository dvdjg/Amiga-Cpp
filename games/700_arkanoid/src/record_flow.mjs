#!/usr/bin/env node
// Flujo de producto del récord de 700: ejecuta el juego, deja que el modo demo puntúe,
// inyecta Escape (salida ordenada con request_stop + flush_saves) y verifica save_record.sav.
//
// Uso:
//   bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --wait-ms 1500
//   node games/700_arkanoid/src/record_flow.mjs [--wait-ms 15000]
import { WinUAEConnection } from '../../../../mcp-winuae-emu/dist/winuae-connection.js';
import { readPng } from '../../../dist/tools/lib/image.js';
import { spawnSync } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import net from 'node:net';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const ARGV = process.argv.slice(2);
const arg = (n, d) => { const i = ARGV.indexOf(n); return i >= 0 && i + 1 < ARGV.length ? ARGV[i + 1] : d; };
const WAIT_MS = parseInt(arg('--wait-ms', '15000'), 10);
const CONFIG = arg('--config', 'A500_release');
const GDB_PORT = parseInt(process.env.WINUAE_GDB_PORT || '2395', 10);
const SIDE_PORT = parseInt(process.env.WINUAE_SIDE_CHANNEL_PORT || '2455', 10);
const RUN_DIR = path.join(ROOT, 'out/run/700_arkanoid', CONFIG);
const DH1 = path.join(RUN_DIR, 'dh1');
const SAVE = path.join(DH1, 'save_record.sav');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

class Side {
	constructor(port) { this.port = port; this.pending = ''; this.buf = []; this.waiters = []; }
	async connect() {
		this.socket = net.createConnection({ host: '127.0.0.1', port: this.port });
		this.socket.setEncoding('utf8');
		this.socket.on('data', (ch) => this.onData(ch));
		await new Promise((res, rej) => {
			this.socket.once('connect', res);
			this.socket.once('error', rej);
			setTimeout(() => rej(new Error('timeout conectando canal lateral')), 4000);
		});
		await this.readLine();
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
	close() { this.socket?.end(); }
}

function parseSave(file) {
	if (!fs.existsSync(file)) throw new Error(`no existe ${file}`);
	const b = fs.readFileSync(file);
	if (b.length < 10 || b.subarray(0, 4).toString('ascii') !== 'ESV1') throw new Error('cabecera ESV1 ausente');
	const len = b.readUInt16LE(4);
	const crc = b.readUInt32LE(6);
	if (b.length !== 10 + len) throw new Error(`tamano=${b.length} esperado=${10 + len}`);
	let actual = 2166136261 >>> 0;
	for (let i = 0; i < len; i++) actual = Math.imul(actual ^ b[10 + i], 16777619) >>> 0;
	if (actual !== crc) throw new Error(`CRC 0x${crc.toString(16)} != 0x${actual.toString(16)}`);
	const p = b.subarray(10);
	if (p.length !== 4) throw new Error(`payload de record con ${p.length} bytes (esperado 4)`);
	return p.readUInt32LE(0);
}

const FONT_DIGITS = {
	'0': ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
	'1': ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '###..'],
	'2': ['.###.', '#...#', '....#', '...#.', '..#..', '.#...', '#####'],
	'3': ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
	'4': ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
	'5': ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
	'6': ['..##.', '.#...', '#....', '####.', '#...#', '#...#', '.###.'],
	'7': ['#####', '....#', '...#.', '..#..', '.#...', '.#...', '.#...'],
	'8': ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
	'9': ['.###.', '#...#', '#...#', '.####', '....#', '...#.', '.##..'],
};
const FONT_HI = {H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
	I: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '#####']};

function decodeGlyphs(img, baseX, baseY, count, font) {
	let out = '';
	for (let i = 0; i < count; i++) {
		let matched = '?';
		for (const [ch, rows] of Object.entries(font)) {
			let ok = true;
			for (let gy = 0; gy < 7 && ok; gy++) {
				for (let gx = 0; gx < 5 && ok; gx++) {
					const cx = baseX + i * 8 + 1 + gx;
					const cy = baseY + gy;
					const ix = 76 + cx * 2;
					const iy = 36 + cy * 2;
					const k = (iy * img.width + ix) * 4;
					const bright = img.data[k] + img.data[k + 1] + img.data[k + 2] > 420;
					const want = rows[gy][gx] === '#';
					if (bright !== want) ok = false;
				}
			}
			if (ok) { matched = ch; break; }
		}
		out += matched;
	}
	return out;
}

function verifyTitleRecord(record) {
	const bash = fs.existsSync('C:\\Program Files\\Git\\bin\\bash.exe')
		? 'C:\\Program Files\\Git\\bin\\bash.exe' : 'bash';
	const shot = path.join(ROOT, 'out/tmp/700_record_title.png');
	const r = spawnSync(bash, ['tools/run/run-demo.sh', 'games/700_arkanoid', '--config', CONFIG,
		'--wait-ms', '600', '--settle-ms', '600', '--screenshot', shot],
		{ cwd: ROOT, encoding: 'utf8' });
	if (r.status !== 0) throw new Error(`run-demo de título falló: ${(r.stderr || '').slice(-300)}`);
	const img = readPng(shot);
	const hi = decodeGlyphs(img, 128, 24, 2, FONT_HI);
	const shown = decodeGlyphs(img, 144, 24, 6, FONT_DIGITS);
	const want = String(Math.min(record, 999999)).padStart(6, '0');
	if (hi !== 'HI') throw new Error(`etiqueta de título no es HI (leído '${hi}')`);
	if (shown !== want) throw new Error(`título muestra '${shown}' y el récord guardado es '${want}'`);
	return shown;
}

async function main() {
	const builtExe = path.join(ROOT, `out/demos/700_arkanoid/${CONFIG}/700_arkanoid.${CONFIG}.exe`);
	const report = JSON.parse(fs.readFileSync(path.join(RUN_DIR, 'run-report.json'), 'utf8'));
	const runnerUae = path.join(RUN_DIR, 'runner.uae');
	fs.copyFileSync(builtExe, path.join(DH1, 'a.exe'));
	for (const f of [SAVE, `${SAVE}.tmp`]) fs.rmSync(f, { recursive: true, force: true });
	const mapText = fs.readFileSync(report.map, 'utf8');
	const sym = (name) => {
		const m = new RegExp(`0x([0-9a-fA-F]+)\\s+${name}\\b`).exec(mapText);
		return m ? parseInt(m[1], 16) : null;
	};
	const linkStatus = sym('g_eng_run_status');
	const linkKey = sym('g_automation_keycode');
	const statusAddr = report.sideChannel?.runtimeAddress;
	if (linkStatus === null || linkKey === null || !statusAddr) {
		throw new Error('run-report/map sin runtimeAddress o simbolos de automatizacion');
	}
	const keyAddr = linkKey + (statusAddr - linkStatus);
	process.env.WINUAE_GDB_PORT = String(GDB_PORT);
	process.env.WINUAE_SIDE_CHANNEL_PORT = String(SIDE_PORT);
	const conn = new WinUAEConnection({
		winuaePath: path.resolve(ROOT, '../WinUAE-DBG/bin').replace(/\\/g, '/'),
		configFile: runnerUae.replace(/\\/g, '/'),
		gdbPort: GDB_PORT,
	});
	const side = new Side(SIDE_PORT);
	let lockHeld = false;
	try {
		await conn.connect({ forceBreak: false, initializeStopped: true });
		await conn.getProtocol().continue();
		await sleep(1500);
		await side.connect();
		let ready = false;
		const t0 = Date.now();
		while (Date.now() - t0 < 15000) {
			const st = await side.cmd(`runstatus 0x${statusAddr.toString(16)}`);
			if (st.magic === '0x454e4752' && st.state === 3) { ready = true; break; }
			await sleep(150);
		}
		if (!ready) throw new Error('700 no alcanzo READY');
		await side.cmd(`lock acquire record-flow-${process.pid} assist`);
		lockHeld = true;
		await sleep(WAIT_MS);
		const p = conn.getProtocol();
		for (let i = 0; i < 6; i++) {
			await p.writeMemory(keyAddr, Buffer.from([0x45]));
			await sleep(160);
			await p.writeMemory(keyAddr, Buffer.from([0xff]));
			await sleep(120);
		}
		await sleep(2000);
	} finally {
		if (lockHeld) await side.cmd(`lock release record-flow-${process.pid}`).catch(() => {});
		side.close();
		await conn.disconnect(true).catch(() => {});
	}
	const record = parseSave(SAVE);
	if (fs.existsSync(`${SAVE}.tmp`)) throw new Error('quedo save_record.sav.tmp tras flush_saves()');
	if (record === 0) throw new Error('record guardado es 0');
	const shown = verifyTitleRecord(record);
	console.log(`[record] OK: Escape provoco request_stop+flush_saves; record=${record} en dh1/save_record.sav; título HI=${shown} verificado por píxeles`);
}

main().catch((e) => {
	console.error(`[record] FAIL: ${e instanceof Error ? e.message : String(e)}`);
	process.exit(1);
});
