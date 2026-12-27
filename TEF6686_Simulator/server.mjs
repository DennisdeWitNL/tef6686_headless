// Start de firmware in de ESP32-emulator en verbindt de "USB-poort" daarvan met
//  - de webpagina op http://localhost:8686
//  - XDR-GTK via netwerk: localhost, poort 7373, wachtwoord "password"
// Alles luistert alleen op deze computer. Geen npm-pakketten nodig.
import { spawn } from 'node:child_process';
import { createHash, randomBytes } from 'node:crypto';
import { closeSync, existsSync, openSync, readFileSync, writeSync } from 'node:fs';
import http from 'node:http';
import net from 'node:net';
import path from 'node:path';

const ROOT = import.meta.dirname;
const TOOLS = path.join(ROOT, '.tools');
const HOST = '127.0.0.1';
const FLASH = process.env.FLASH || path.join(ROOT, 'flash.bin');    // Elke simulator zijn eigen bestand
const WEB_PORT = Number(process.env.WEB_PORT || 8686);
const XDR_PORT = Number(process.env.XDR_PORT || 7373);
const PASSWORD = process.env.XDR_PASSWORD || 'password';

if (!existsSync(FLASH)) {
  console.error('Not built yet. First run: python3 setup.py');
  process.exit(1);
}

// De nagebootste zenders sturen de tijd mee in de RDS. Die geven we door via een ongebruikt stukje flash (zie FakeTEF.cpp)
const clock = Buffer.alloc(12);
clock.write('SIMT', 'latin1');
clock.writeUInt32LE(Math.floor(Date.now() / 1000), 4);
clock.writeInt32LE(Math.round(-new Date().getTimezoneOffset() / 30), 8);    // Halve uren
const flash = openSync(FLASH, 'r+');
writeSync(flash, clock, 0, clock.length, 0xE000);
closeSync(flash);

// ---- Emulator ----
const qemu = spawn(path.join(TOOLS, 'qemu/bin/qemu-system-xtensa'), [
  '-machine', 'esp32', '-m', '4M', '-display', 'none', '-monitor', 'none', '-serial', 'stdio',
  '-drive', `file=${FLASH},if=mtd,format=raw`,
  '-global', 'driver=timer.esp32.timg,property=wdt_disable,value=true',
], { env: { ...process.env, DYLD_LIBRARY_PATH: path.join(TOOLS, 'lib') }, stdio: ['pipe', 'pipe', 'inherit'] });

let connected = false;      // De firmware heeft "x" met OK beantwoord
const clients = new Set();  // Functies die een regel van de firmware ontvangen
let rest = '';

const toFirmware = line => qemu.stdin.write(line + '\n');

qemu.stdout.on('data', chunk => {
  const lines = (rest + chunk.toString('latin1')).split('\n');
  rest = lines.pop();
  for (const line of lines) {
    if (process.env.DEBUG) console.log('<', line);
    if (!connected && line.trim() === 'OK') {
      connected = true;
      toFirmware('d1');       // Ook de gegevens voor het virtuele display
      console.log('The firmware is running and connected.');
    }
    if (line.startsWith('ERROR:')) console.error('Firmware:', line);
    if (connected) for (const send of clients) send(line);
  }
});
qemu.stdin.on('error', () => {});
qemu.on('error', error => { console.error('The emulator does not start:', error.message); process.exit(1); });
qemu.on('exit', code => { console.error('Emulator stopped', code ?? ''); process.exit(code ?? 0); });
const knock = setInterval(() => connected ? clearInterval(knock) : toFirmware('x'), 1000);

// Alleen echte commando's. X (verbreken) stopt hier: anders verliest de andere client zijn verbinding ook.
function fromClient(line) {
  line = line.trim();
  if (!/^[A-Za-z][\w.,-]{0,14}$/.test(line) || line === 'X' || line[0] === 'd') return;
  if (process.env.DEBUG) console.log('>', line);
  if (connected) toFirmware(line);
}

// Het scherm van de firmware (#) en de antwoorden daarbij: alleen voor wie erom vraagt, met s1
const isScreen = line => /^(#|[ke]\s*$|s[01bk]\s*$)/.test(line);
const mirrors = new Set();

// ---- Webpagina: Server-Sent Events heen, POST terug ----
const allowedHosts = new Set([`localhost:${WEB_PORT}`, `127.0.0.1:${WEB_PORT}`]);
const web = http.createServer((req, res) => {
  const origin = req.headers.origin;
  if (!allowedHosts.has(req.headers.host) || (origin && !allowedHosts.has(origin.replace('http://', '')))) {
    res.writeHead(403).end();
  } else if (req.method === 'GET' && req.url === '/') {
    res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-store' });
    res.end(readFileSync(path.join(ROOT, 'public/index.html')));
  } else if (req.method === 'GET' && req.url === '/display-assets.js') {
    res.writeHead(200, { 'Content-Type': 'text/javascript; charset=utf-8', 'Cache-Control': 'no-store' });
    res.end(readFileSync(path.join(ROOT, 'public/display-assets.js')));
  } else if (req.method === 'GET' && req.url === '/events') {
    res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-store' });
    res.write(': hello\n\n');
    const send = line => { if (line && !isScreen(line)) res.write(`data: ${line.replace(/\r/g, '')}\n\n`); };
    clients.add(send);
    req.on('close', () => clients.delete(send));
  } else if (req.method === 'POST' && req.url === '/send') {
    let body = '';
    req.on('data', d => { body += d; if (body.length > 1000) req.destroy(); });
    req.on('end', () => { body.split('\n').forEach(fromClient); res.writeHead(204).end(); });
  } else {
    res.writeHead(404).end();
  }
});

// ---- XDR-GTK: de aanmelding die de firmware zelf via wifi gebruikt ----
const xdr = net.createServer(socket => {
  const salt = Array.from(randomBytes(16), b => String.fromCharCode(97 + b % 26)).join('');
  const expected = createHash('sha1').update(salt + PASSWORD).digest('hex');
  let display = false, mpx = false;                         // XDR-GTK krijgt de gegevens voor het display ($) en het MPX-spectrum (p) niet, de Qt-app vraagt erom met d1 en p1
  const send = line => { if ((!isScreen(line) || mirrors.has(send)) && (line[0] !== '$' || display) && (line[0] !== 'p' || mpx)) socket.write(line + '\n', 'latin1'); };
  let buffer = '', allowed = false;
  socket.setNoDelay(true);
  socket.write(salt + '\n');                               // Niet via send(): een begroeting met een p leek op een MPX-regel
  socket.on('data', chunk => {
    const lines = (buffer + chunk.toString('latin1')).split('\n');
    buffer = lines.pop();
    if (buffer.length > 200) return socket.destroy();
    for (const line of lines) {
      if (allowed && /^d[01]\s*$/.test(line)) display = line[1] === '1';
      else if (allowed && /^s0\s*$/.test(line)) { mirrors.delete(send); if (!mirrors.size) fromClient(line); }
      else if (allowed) { if (/^s1\s*$/.test(line)) mirrors.add(send); if (/^p[01]\s*$/.test(line)) mpx = true; fromClient(line); }
      else if (line.trim() === expected) {
        allowed = true;
        send('o1,0');
        clients.add(send);
        console.log('XDR-GTK connected.');
      } else { send('a0'); return socket.end(); }
    }
  });
  socket.on('error', () => {});
  socket.on('close', () => { clients.delete(send); if (mirrors.delete(send) && !mirrors.size) toFirmware('s0'); if (allowed) console.log('XDR-GTK disconnected.'); });
});

function listen(server, port, text) {
  server.on('error', error => { console.error(`Port ${port}: ${error.message}`); stop(1); });
  server.listen(port, HOST, () => console.log(text));
}
function stop(code = 0) { qemu.kill(); process.exit(code); }
process.on('SIGINT', () => stop());
process.on('SIGTERM', () => stop());
listen(web, WEB_PORT, `Virtual display: http://localhost:${WEB_PORT}`);
listen(xdr, XDR_PORT, `XDR-GTK:          localhost, port ${XDR_PORT}, password "${PASSWORD}"`);
