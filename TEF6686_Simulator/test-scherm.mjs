// Bedient de echte firmware zoals de Qt-app: via het scherm, de knoppen, de draaiknop en aanraken. Starten: node test-scherm.mjs
// Kan tegelijk met test.mjs draaien. Met een map erachter komen de schermen daar als .ppm in.
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';

const XDR = 17374, [, , shots] = process.argv, ROOT = import.meta.dirname;
const temp = mkdtempSync(path.join(os.tmpdir(), 'tef-')), flash = path.join(temp, 'flash.bin');
copyFileSync(path.join(ROOT, 'flash.bin'), flash);
const server = spawn(process.execPath, [path.join(ROOT, 'server.mjs')], { env: { ...process.env, WEB_PORT: 18687, XDR_PORT: XDR, FLASH: flash }, stdio: ['ignore', 'pipe', 'inherit'] });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let failed = 0;
const check = (name, ok, extra = '') => { console.log(ok ? 'ok   ' : 'FOUT ', name, extra); if (!ok) failed++; };
async function until(test, ms) {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(50)) { const r = test(); if (r) return r; }
  return null;
}

// ---- Een client met een scherm: zie remote.cpp van de firmware voor de opdrachten ----
class Client {
  picture = new Uint16Array(320 * 240); table = new Uint16Array(256);
  lines = []; bytes = 0; errors = []; light = 255; keys = 0;
  constructor() {
    let rest = Buffer.alloc(0), salt = true;
    this.socket = net.connect(XDR, '127.0.0.1');
    this.socket.on('error', () => {});
    this.socket.on('data', data => {
      this.bytes += data.length;
      rest = Buffer.concat([rest, data]);
      for (let end; (end = rest.indexOf(10)) >= 0; rest = rest.subarray(end + 1)) {
        const line = rest.subarray(0, end);
        if (salt) { salt = false; this.send(createHash('sha1').update(line.toString() + 'password').digest('hex') + '\nx'); }
        else if (line[0] === 35) try { this.draw(line); } catch (error) { this.errors.push(error.message); }
        else this.lines.push(line.toString('latin1').trim());
      }
    });
    this.alive = setInterval(() => this.send('k' + this.keys), 500);
  }
  send(text) { this.socket.write(text + '\n'); }
  close() { clearInterval(this.alive); this.socket.destroy(); }
  draw(line) {
    const d = []; let p = 0;
    for (let i = 1; i < line.length; i++) d.push(line[i] === 16 ? line[++i] ^ 64 : line[i]);
    const byte = () => { if (p >= d.length) throw Error('regel te kort'); return d[p++]; }, two = () => byte() << 8 | byte();
    const enter = color => { this.table[(color * 0x9E37 & 0xFFFF) >> 8] = color; };
    const place = (x, y, w, h = 1) => { if (x + w > 320 || y + h > 240) throw Error('buiten beeld'); return y * 320 + x; };
    while (p < d.length) {
      const order = String.fromCharCode(byte());
      if (order === 'S') { this.picture.fill(0); this.table.fill(0); }
      else if (order === 'C') enter(two());
      else if (order === 'P') { const at = place(two(), byte(), 1); this.picture[at] = this.table[byte()]; }
      else if (order === 'F') {
        const x = two(), y = byte(), w = two(), h = byte(), at = place(x, y, w, h), color = this.table[byte()];
        for (let i = 0; i < h; i++) this.picture.fill(color, at + i * 320, at + i * 320 + w);
      } else if (order === 'I') {
        const x = two(), y = byte(), w = two(), at = place(x, y, w);
        for (let i = 0, n; i < w; i += n) {
          const token = byte();
          n = token < 0xC0 ? (token & 63) + 1 : 1;
          if (i + n > w) throw Error('rij te lang');
          if (token < 0x40) this.picture.fill(this.table[byte()], at + i, at + i + n);
          else if (token < 0x80) for (let k = i; k < i + n; k++) this.picture[at + k] = this.picture[at + k - 320];
          else if (token < 0xC0) for (let k = i; k < i + n; k++) this.picture[at + k] = this.table[byte()];
          else { const color = two(); enter(color); this.picture[at + i] = color; }
        }
      } else if (order === 'M') {
        const x = two(), y = byte(), w = two(), n = byte(), at = place(x, y, w);
        this.picture.copyWithin(at, at + n, at + w);
        for (let i = w - n; i < w; i++) this.picture[at + i] = this.table[byte()];
      } else if (order === 'L') this.light = byte();
      else if (order === 'N') byte();
      else throw Error('onbekende opdracht ' + order);
    }
  }
  async press(keys, ms = 150) {                           // Bij meer toetsen gaat de eerste iets eerder omlaag
    this.keys = 0;
    for (const key of keys) { this.keys |= key; this.send('k' + this.keys); await sleep(200); }
    await sleep(Math.max(0, ms - 200));
    this.send('k' + (this.keys = 0));
    await sleep(900);
  }
  async touch(x, y) { this.send(`q${x},${y}`); await sleep(120); this.send('q'); await sleep(900); }
  // Vingerafdruk van een deel van het beeld
  area(x, y, w, h) { const hash = createHash('sha1'); for (let i = y; i < y + h; i++) hash.update(new Uint8Array(this.picture.slice(i * 320 + x, i * 320 + x + w).buffer)); return hash.digest('hex').slice(0, 8); }
  same(part, hash, ms = 4000) { return until(() => this.area(...part) === hash, ms); }
  other(part, hash, ms = 4000) { return until(() => this.area(...part) !== hash, ms); }
  shot(name) {
    if (!shots) return;
    const rgb = Buffer.alloc(320 * 240 * 3);
    this.picture.forEach((c, i) => { rgb[i * 3] = (c >> 11) * 255 / 31; rgb[i * 3 + 1] = (c >> 5 & 63) * 255 / 63; rgb[i * 3 + 2] = (c & 31) * 255 / 31; });
    writeFileSync(path.join(shots, name + '.ppm'), Buffer.concat([Buffer.from('P6 320 240 255\n'), rgb]));
  }
}
const BAND = 1, MODE = 2, BW = 4, KNOB = 8;
const FREQ = [80, 45, 165, 50], TITLE = [0, 0, 320, 30], PLOT = [0, 100, 320, 80], ALL = [0, 0, 320, 240], BODY = [0, 30, 320, 210], SIDE = [0, 34, 44, 66];

try {
  let log = '';
  server.stdout.on('data', d => { log += d; });
  check('firmware start', await until(() => log.includes('verbonden.'), 25000));
  let c = new Client();
  await until(() => c.lines.includes('OK'), 5000);
  check('zonder s1 geen scherm', !c.bytes || c.picture.every(p => p === 0));
  c.send('s1');
  check('scherm aan', await until(() => c.lines.includes('s1'), 3000) && await until(() => new Set(c.picture).size > 5, 4000));
  c.send('T98000'); await sleep(4000); c.shot('hoofd');
  const main = c.area(...SIDE), f98 = c.area(...FREQ);
  let from = c.bytes; await sleep(3000);
  check('hoofdscherm past ruim door de USB-poort', c.bytes - from < 3 * 40000 && c.bytes - from > 100, `${Math.round((c.bytes - from) / 3000)} kB/s`);

  c.send('r1');
  check('draaiknop: omhoog afstemmen', await until(() => c.lines.some(l => /^T98[01]\d\d$/.test(l) && l !== 'T98000'), 3000) && await c.other(FREQ, f98), c.lines.findLast(l => l[0] === 'T'));
  c.send('r-1');
  check('en terug', await c.same(FREQ, f98));

  await c.press([MODE], 1400);
  const menu = c.area(...ALL); c.shot('menu');
  check('lang MODE: menu', c.area(...SIDE) !== main);
  c.send('r-1');
  check('draaiknop in het menu', await c.other(ALL, menu)); await sleep(500);
  await c.touch(80, 93); const audio = c.area(...TITLE); c.shot('audio');
  check('aanraken: Audio settings', audio !== menu);
  await c.touch(10, 12); await c.touch(235, 213); c.shot('spellen');
  check('aanraken: Games', c.area(...TITLE) !== audio);
  await c.press([KNOB]); await c.press([KNOB]); await sleep(500);
  const game = c.area(...ALL); await sleep(700); c.shot('snake');
  check('Snake beweegt', c.area(...ALL) !== game);
  c.close(); await sleep(500);

  c = new Client();                                       // Midden in een spel weggegaan: de volgende krijgt het hoofdscherm
  await until(() => c.lines.includes('OK'), 8000); c.send('s1');
  check('na een spel verlaten weer het hoofdscherm', await c.same(SIDE, main, 15000)); c.shot('terug');
  c.send('T98000'); await sleep(2500);

  await c.press([BW, BAND], 600); await sleep(1500); c.shot('mpx');
  const mpx = c.area(...PLOT); await sleep(1500);
  check('BW + BAND: MPX beweegt', c.area(...PLOT) !== mpx);
  await c.press([MODE]); await sleep(500);
  await c.press([BAND], 1300); await sleep(1500); c.shot('rds');
  check('lang BAND: uitgebreide RDS', c.area(...SIDE) !== main);
  await c.press([BAND]);
  check('kort BAND: terug', await c.same(SIDE, main));

  await c.press([BAND, MODE], 2100); c.shot('slot');
  const locked = c.area(...SIDE), f = c.area(...FREQ);
  c.send('r3'); await sleep(1000);
  check('BAND + MODE: op slot', locked !== main && c.area(...FREQ) === f);
  await c.press([BAND, MODE], 2100);
  check('en weer los', await c.same(SIDE, main));

  c.send('i');
  check('keuze van het kristal', await until(() => c.lines.some(l => /^i\d+,9216,[01]$/.test(l)), 3000), c.lines.findLast(l => l[0] === 'i'));
  c.send('T98000'); await sleep(1500); c.send('p1'); await sleep(1000);
  await c.press([BW, BAND], 600); await sleep(1000); await c.press([MODE]); await sleep(1000); from = c.lines.length;
  check('MPX op het scherm en daarna weer naar de client', await until(() => c.lines.slice(from).some(l => /^p\d{6},/.test(l)), 5000));
  c.send('p0'); await sleep(300);

  c.send('T648'); await sleep(2500);
  await c.press([BAND], 1300);
  check('lang BAND op AM: scherm gedimd', await until(() => c.light < 40, 3000), c.light);
  await c.press([KNOB]);
  check('toets maakt wakker', await until(() => c.light > 40, 3000), c.light);

  c.send('s0');
  await until(() => c.lines.includes('s0'), 3000); await sleep(300); from = c.bytes;
  const count = c.lines.length; clearInterval(c.alive); await sleep(1500);
  check('scherm uit, protocol loopt door', c.lines.length > count && c.bytes - from < 5000);
  check('geen fouten in de tekenopdrachten', !c.errors.length, c.errors.slice(0, 3).join('; '));
  c.close();
} catch (error) { check('test', false, error.stack); }
server.kill();
rmSync(temp, { recursive: true, force: true });
console.log(failed ? `${failed} test(s) mislukt` : 'Alles goed');
process.exit(failed ? 1 : 0);
