// Start de simulator op eigen poorten en controleert de echte firmware van buitenaf. Starten: node test.mjs
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import net from 'node:net';
import path from 'node:path';

const WEB = 18686, XDR = 17373, base = `http://localhost:${WEB}`;
const server = spawn(process.execPath, [path.join(import.meta.dirname, 'server.mjs')], { env: { ...process.env, WEB_PORT: WEB, XDR_PORT: XDR }, stdio: 'inherit' });
const lines = [];
let failed = 0;
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function until(test, ms) {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(50)) { const r = test(); if (r) return r; }
  return null;
}
const check = (name, ok, extra = '') => { console.log(ok ? 'ok   ' : 'FOUT ', name, extra); if (!ok) failed++; };
const send = body => fetch(base + '/send', { method: 'POST', body });
// Stuurt een commando en wacht op een regel die daarna komt
async function ask(command, pattern, ms = 5000) {
  const from = lines.length;
  await send(command);
  return until(() => lines.slice(from).map(l => pattern.exec(l)).find(Boolean), ms);
}
function ps(from) {
  const name = Array(8).fill('_');
  for (const l of lines.slice(from)) {
    const m = /^R([0-9A-F]{4})[0-9A-F]{4}([0-9A-F]{4})/.exec(l);
    if (!m) continue;
    const b = parseInt(m[1], 16), d = parseInt(m[2], 16);
    if (b >> 12 === 0) { name[(b & 3) * 2] = String.fromCharCode(d >> 8); name[(b & 3) * 2 + 1] = String.fromCharCode(d & 255); }
  }
  return name.join('');
}
try {
  let events;
  for (let i = 0; i < 100 && !events; i++) { events = await fetch(base + '/events').catch(() => null); if (!events) await sleep(100); }
  (async () => {
    let rest = '';
    for await (const chunk of events.body.pipeThrough(new TextDecoderStream())) {
      const parts = (rest + chunk).split('\n'); rest = parts.pop();
      for (const p of parts) if (p.startsWith('data: ')) lines.push(p.slice(6));
    }
  })().catch(() => {});
  const start = Date.now();
  const booted = await until(() => lines.includes('OK'), 25000);
  check('firmware start en antwoordt', booted, `${((Date.now() - start) / 1000).toFixed(1)} s`);
  if (!booted) throw new Error('zonder firmware heeft de rest geen zin');

  let from = lines.length;
  check('afstemmen op 98,0', await ask('T98000', /^T98000$/));
  check('PI-code', await until(() => lines.slice(from).includes('P8306'), 8000));
  check('zendernaam', await until(() => ps(from) === 'RADIOSIM', 8000), ps(from));
  const s = await ask('', /^Ss([\d.]+),/);
  check('sterk signaal in stereo', s && Math.abs(s[1] - 71.9) < 3, s?.[1] + ' dBf');
  const more = await ask('', /^\$(-?\d+(?:,-?\d+){17})$/), v = more ? more[1].split(',').map(Number) : [];
  check('schermgegevens', v.length === 18 && v[4] > 30 && v[5] > 300 && v[12] === 1 && v[13] === 1, more?.[0]);   // C/N, zwaai, FM, RDS
  check('iMS aan', await ask('G01', /^\$(?:-?\d+,){8}1,0,/)); await send('G00');
  check('klok in RDS', await until(() => lines.some(l => /^R4/.test(l)), 6000));
  check('mono', await ask('B1', /^SM/)); await send('B0');
  check('MPX-spectrum aan', await ask('p1', /^p1$/));
  await sleep(2500);
  const mpxLine = await ask('', /^p(\d+),(\d+),0,(\d+),(\d+),(-?\d+),([0-9A-F]+)$/);
  const bins = mpxLine ? mpxLine[6].match(/../g).map(h => parseInt(h, 16)) : [], bin = f => Math.round(f * mpxLine?.[2] / mpxLine?.[1]);
  const top = (a, b) => Math.max(...bins.slice(bin(a), bin(b) + 1));
  check('MPX: piloot, stereo en RDS', bins.length === 236 && Math.abs(mpxLine[3] - 67) < 8 && mpxLine[4] > 10 && top(18500, 19500) > top(24000, 28000) + 20
    && top(34500, 41500) > top(24000, 28000) + 20 && top(55500, 58500) > top(64000, 72000) + 15, mpxLine?.slice(1, 6).join());
  from = lines.length; await sleep(3000);
  const seconds = lines.slice(from);
  check('MPX: tempo, en RDS loopt door', seconds.filter(l => l[0] === 'p').length > 9 && seconds.filter(l => l[0] === 'R').length > 20, `${seconds.filter(l => l[0] === 'p').length} spectra en ${seconds.filter(l => l[0] === 'R').length} RDS-groepen in 3 s`);
  from = lines.length; await ask('T648', /^T648$/); await sleep(700); const quiet = lines.length; await sleep(700);
  check('MPX stil op AM', !lines.slice(quiet).some(l => l[0] === 'p'));
  check('MPX kan niet starten op AM', await ask('p1', /^p-1$/));
  await ask('T98000', /^T98000$/); check('MPX weer aan op FM', await ask('p1', /^p1$/) && await ask('', /^p\d{6},/));
  await ask('p0', /^p0$/); from = lines.length; await sleep(500);
  check('MPX uit', !lines.slice(from).some(l => l[0] === 'p'));
  const weak = await ask('T99000', /^S\w(-?[\d.]+),/); await sleep(500);
  const noise = await ask('', /^S\w(-?[\d.]+),/);
  check('ruis op 99,0', weak && noise && noise[1] < 20, noise?.[1] + ' dBf');
  const seek = await ask('C2', /^C0$/, 100);
  const found = seek || await until(() => lines.at(-1) && lines.slice(-400).includes('T100700'), 25000);
  check('zoeken vindt 100,7', found && lines.includes('T100700'));
  const scan = await ask('Sa87500\nSb108000\nSc100\nSw0\nS', /^U(.*)/, 25000);
  const points = scan ? [...scan[1].matchAll(/(\d+) = (-?\d+)/g)].map(p => [+p[1], +p[2]]) : [];
  const at = f => points.find(p => p[0] === f)?.[1];
  check('bandscan', points.length === 206 && at(98000) > 60 && at(99000) < 25, `${points.length} punten, 98,0=${at(98000)} 99,0=${at(99000)}`);
  check('middengolf', await ask('T648', /^T648$/));
  const am = await until(() => /^Sm([\d.]+),/.exec(lines.at(-2) || ''), 3000); await sleep(500);
  check('signaal op 648 kHz', am && /^Sm(6[0-9])/.test(lines.findLast(l => l.startsWith('S'))), lines.findLast(l => l.startsWith('S')));

  // Modulaties: wat kan, wat niet kan, en of de zender er nog is
  const screen = async ms => { await sleep(ms); return lines.findLast(l => l.startsWith('$')).slice(1).split(',').map(Number); };
  let d;
  check('USB kan niet op middengolf', await ask('m1', /^m-1$/));
  check('SAM kan daar wel', await ask('m6', /^m6$/) && (d = await screen(900))[16] === 6 && d[0] > 400, d?.join()); await ask('m0', /^m0$/);
  await ask('T14200', /^T14200$/);
  for (const [mode, name] of ['AM', 'USB', 'LSB', 'NFM', 'CW', 'RTTY', 'SAM', '', 'PSK31'].entries()) if (name)
    check(name + ' op 14200 kHz', await ask('m' + mode, new RegExp(`^m${mode}$`)) && (d = await screen(1200))[16] === mode && d[12] === 5 && d[0] > 350, d?.join());
  await ask('m1', /^m1$/);
  check('USB op 14200,5 kHz', await ask('t1420050', /^t1420050$/) && (d = await screen(400))[17] === 50 && d[0] > 350, d?.join());
  await ask('T98000', /^T98000$/);
  check('AM kan niet op 98 MHz', await ask('m0', /^m-1$/));
  await ask('T145500', /^T145500$/);
  for (const [mode, name] of ['AM', 'USB', 'LSB', 'NFM', 'CW', 'RTTY', 'SAM'].entries())
    check(name + ' op 145,5 MHz', await ask('m' + mode, new RegExp(`^m${mode}$`)) && (d = await screen(1200))[16] === mode && d[12] === 6 && d[0] > 250, d?.join());
  check('blijft in AM op 121,5 MHz', await ask('m0\nT121500', /^T121500$/) && (d = await screen(900))[12] === 6 && d[0] > 350, d?.join());
  check('100 Hz op 121,5 MHz', await ask('t12150040', /^t12150040$/));
  check('weer gewoon FM', await ask('m7', /^T121500$/) && (d = await screen(900))[12] === 1 && d[16] === 7, d?.join());
  from = lines.length;
  check('daarna werkt RDS weer', await ask('T98000', /^T98000$/) && await until(() => lines.slice(from).includes('P8306'), 8000));

  // Aanmelden zoals XDR-GTK
  const login = password => new Promise(done => {
    const socket = net.connect(XDR, '127.0.0.1'); let text = '', sent = false;
    socket.on('data', d => {
      text += d;
      if (!sent && text.includes('\n')) { sent = true; socket.write(createHash('sha1').update(text.trim() + password).digest('hex') + '\nx\nT91600\n'); }
      if (/^a0$/m.test(text) || /^T91600$/m.test(text)) { socket.destroy(); done(text); }
    });
    setTimeout(() => { socket.destroy(); done(text); }, 6000);
  });
  const good = await login('password');
  check('XDR-GTK-aanmelding', /^o1,0$/m.test(good) && /^OK$/m.test(good) && /^T91600$/m.test(good));
  check('verkeerd wachtwoord geweigerd', /^a0$/m.test(await login('fout')));
  check('geen schermgegevens naar XDR-GTK', !good.includes('$'));
  check('andere website geweigerd', (await fetch(base + '/send', { method: 'POST', body: 'T98000', headers: { Origin: 'http://example.com' } })).status === 403);
} catch (error) { check('test', false, error.stack); }
server.kill();
console.log(failed ? `${failed} test(s) mislukt` : 'Alles goed');
process.exit(failed ? 1 : 0);
