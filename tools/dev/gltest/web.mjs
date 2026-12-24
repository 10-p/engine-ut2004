// web.mjs -- run GLTest's web build in a headless Chromium of its own and save its images.
//
//   node tools/dev/gltest/web.mjs <build dir> <out dir> [es3|es3general|es3astc|es3etc2]
//   python3 tools/dev/gltest/compare.py <run.sh's out dir>/es3 <out dir>
//
// A build configured with -DUE_BUILD_GLTEST=ON. CHROMIUM names the browser (default: chromium). It is driven through
// the DevTools protocol; the profile is a temporary one.
import { createServer } from 'node:http';
import { spawn } from 'node:child_process';
import { mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, basename, extname } from 'node:path';

const [build, out, device = 'es3'] = process.argv.slice(2);
if (!out) { console.error('usage: web.mjs <build dir> <out dir> [es3|es3general|es3astc|es3etc2]'); process.exit(2); }
const dir = join(build, 'Source/GLTest');
mkdirSync(out, { recursive: true });

const page = `<!doctype html><canvas id=canvas width=320 height=240></canvas><script>
var Module = { arguments: ['${device}', '/out'], canvas: document.getElementById('canvas'),
  print: t => console.log(t), printErr: t => console.log(t),
  onAbort: w => { globalThis.gltestResult = 'abort: ' + w; } };
</script><script src=GLTest.js></script>`;
const types = { '.js': 'text/javascript', '.wasm': 'application/wasm', '.html': 'text/html' };
const server = createServer((req, res) => {
  const name = basename(req.url.split('?')[0]) || 'index.html';
  try {
    const body = name === 'index.html' ? page : readFileSync(join(dir, name));
    res.writeHead(200, { 'content-type': types[extname(name)] || 'application/octet-stream',
      'cross-origin-opener-policy': 'same-origin', 'cross-origin-embedder-policy': 'require-corp' });
    res.end(body);
  } catch { res.writeHead(404); res.end(); }
});
await new Promise(r => server.listen(0, '127.0.0.1', r));

const profile = mkdtempSync(join(tmpdir(), 'gltest-'));
const args = ['--headless=new', '--no-first-run', `--user-data-dir=${profile}`, '--remote-debugging-port=0',
  '--enable-unsafe-swiftshader', ...(process.env.CHROMIUM_ARGS || '--use-angle=swiftshader').split(' '), 'about:blank'];
const browser = spawn(process.env.CHROMIUM || 'chromium', args, { stdio: ['ignore', 'ignore', 'pipe'] });
let status = 1;
try {
  const ws = await new Promise((resolve, reject) => {
    let text = '';
    browser.stderr.on('data', d => { text += d; const m = text.match(/ws:\/\/\S+/); if (m) resolve(m[0]); });
    browser.on('exit', () => reject(new Error('the browser ended: ' + text)));
  });
  const socket = new WebSocket(ws);
  await new Promise(r => { socket.onopen = r; });
  let id = 0; const waiting = new Map(); const log = []; let failed;
  socket.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.id) { waiting.get(m.id)(m); waiting.delete(m.id); }
    else if (m.method === 'Runtime.consoleAPICalled') log.push(m.params.args.map(a => a.value ?? a.description).join(' '));
    else if (m.method === 'Log.entryAdded') log.push('[browser] ' + m.params.entry.text);
    else if (m.method === 'Runtime.exceptionThrown') { const d = m.params.exceptionDetails; failed = `exception: ${d.exception?.description || d.text}`; log.push('[exception] ' + (d.exception?.description || d.text)); }
  };
  const send = (method, params = {}, sessionId) => new Promise(r => { waiting.set(++id, r); socket.send(JSON.stringify({ id, method, params, sessionId })); });
  const { result: { targetId } } = await send('Target.createTarget', { url: 'about:blank' });
  const { result: { sessionId } } = await send('Target.attachToTarget', { targetId, flatten: true });
  await send('Runtime.enable', {}, sessionId);
  await send('Log.enable', {}, sessionId);
  await send('Page.navigate', { url: `http://127.0.0.1:${server.address().port}/` }, sessionId);
  const evaluate = async expression => (await send('Runtime.evaluate', { expression, returnByValue: true }, sessionId)).result?.result?.value;
  let result;
  for (let i = 0; i < 220 && result === undefined && !failed; i++) {
    await new Promise(r => setTimeout(r, 250));
    result = await evaluate('globalThis.gltestResult');
  }
  const names = await evaluate("Module.FS.readdir('/out').filter(n => n.endsWith('.ppm'))") || [];
  for (const name of names) {
    const data = await evaluate(`(() => { const d = Module.FS.readFile('/out/${name}'); let s = ''; for (let i = 0; i < d.length; i += 8192) s += String.fromCharCode(...d.subarray(i, i + 8192)); return btoa(s); })()`);
    writeFileSync(join(out, name), Buffer.from(data, 'base64'));
  }
  writeFileSync(join(out, 'log.txt'), log.join('\n') + '\n');
  console.log(`result ${result ?? failed}, ${names.length} images, log in ${join(out, 'log.txt')}`);
  status = result === 0 ? 0 : 1;
} finally {
  browser.kill(); server.close();
  await new Promise(r => setTimeout(r, 500));
  rmSync(profile, { recursive: true, force: true });
}
process.exit(status);
