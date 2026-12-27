// Empaquetador de módulos ProTracker M.K. con el mismo diseño que PtPlayer espera:
// cabecera de 1084 B, patrones de 64 filas x 4 canales x 4 B y muestras PCM 8 bits con signo.
export function buildMod({ samples, patterns, orders, title }) {
  const header = Buffer.alloc(1084, 0);
  header.write(String(title || 'Composed').slice(0, 20), 0, 20, 'ascii');
  let o = 20;
  for (let i = 0; i < 31; i++) {
    const s = samples[i] || { name: '', data: [], vol: 0, loopBytes: 0 };
    const lenWords = Math.floor(s.data.length / 2);
    header.write(String(s.name || '').slice(0, 22), o, 22, 'ascii');
    o += 22;
    header.writeUInt16BE(lenWords, o); o += 2;
    header.writeInt8(0, o); o += 1;
    header.writeUInt8(s.vol ?? 0, o); o += 1;
    header.writeUInt16BE(0, o); o += 2; // loop start (palabras)
    header.writeUInt16BE(s.loopBytes > 0 ? Math.floor(s.loopBytes / 2) : 1, o); o += 2;
  }
  header.writeUInt8(orders.length, 950);
  header.writeUInt8(0, 951);
  for (let i = 0; i < 128; i++) header.writeUInt8(i < orders.length ? orders[i] : 0, 952 + i);
  header.write('M.K.', 1080, 4, 'ascii');

  const parts = [header];
  for (const p of patterns) parts.push(Buffer.from(p));
  for (let i = 0; i < 31; i++) {
    const data = (samples[i] && samples[i].data) || [];
    const len = Math.floor(data.length / 2) * 2;
    const buf = Buffer.alloc(len, 0);
    for (let j = 0; j < len; j++) buf[j] = data[j] ? data[j][0] ?? data[j] : 0;
    parts.push(buf);
  }
  return Buffer.concat(parts);
}
