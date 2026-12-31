'use strict';
// What the launcher's main program uses of Electron, over a local web server: its pages are in the app's web view
// (or a browser, on a computer), and page.js there is the other end.
const { EventEmitter } = require('node:events');
const { AsyncLocalStorage } = require('node:async_hooks');
const http = require('node:http'), fs = require('node:fs'), path = require('node:path'), crypto = require('node:crypto');
const codec = require('./codec');
const { fetch, Response } = require('./net');
const host = require('./host');
const unlimited = require('./unlimited'), words = require('./words');

const DATA = process.env.ORRE_DATA, FILES = process.env.ORRE_FILES, LAUNCHER = process.env.ORRE_LAUNCHER;
const TOKEN = process.env.ORRE_TOKEN || crypto.randomBytes(24).toString('hex');
const ANDROID = process.env.ORRE_ANDROID === '1';
const APP_VERSION = JSON.parse(fs.readFileSync(path.join(LAUNCHER, 'package.json'), 'utf8')).version;

// --- app
const app = new EventEmitter();
const places = { userData: DATA, appData: path.dirname(DATA), sessionData: DATA, temp: path.join(DATA, 'temp'),
  documents: FILES, downloads: path.join(FILES, 'Exports'), home: FILES, desktop: FILES, music: FILES, pictures: FILES, logs: path.join(DATA, 'logs') };
let ready;
const isReady = new Promise(resolve => { ready = resolve; });
Object.assign(app, {
  isPackaged: false, name: 'OrreiOS',
  getVersion: () => APP_VERSION, getName: () => 'OrreiOS', getAppPath: () => LAUNCHER,
  getPath: name => { const at = places[name]; if (!at) throw new Error(`No path for ${name}`); fs.mkdirSync(at, { recursive: true }); return at; },
  setPath: (name, at) => { places[name] = at; },
  whenReady: () => isReady, isReady: () => started, requestSingleInstanceLock: () => true,
  quit: () => {}, exit: () => {}, relaunch: () => {}, focus: () => {}, setAppUserModelId: () => {}
});

// --- the pages' connection
const handlers = new Map(), listeners = new Set();
const ipcMain = new EventEmitter();
ipcMain.handle = (channel, handler) => { if (handlers.has(channel)) throw new Error(`Attempted to register a second handler for '${channel}'`); handlers.set(channel, handler); };
ipcMain.removeHandler = channel => handlers.delete(channel);
ipcMain.handleOnce = (channel, handler) => ipcMain.handle(channel, (...args) => { handlers.delete(channel); return handler(...args); });

// Messages to a page wait for it in a short list, as a page asks for them (a long poll): an iPhone closes the app's
// connections while it is in the background, and the page then carries on from the last message it had.
let sequence = 0;
const sent = [];
function send(channel, args) {
  let message;
  try { message = codec.encode([channel, ...args]); } catch (error) { console.error(`${channel}: ${error.message}`); return; }
  sent.push({ id: ++sequence, message });
  if (sent.length > 2000) sent.splice(0, sent.length - 2000);
  for (const wake of [...listeners]) wake();
}
function poll(after, response) {
  const answer = () => {
    const fresh = sent.filter(each => each.id > after);
    if (!fresh.length) return false;
    finish(fresh);
    return true;
  };
  const finish = fresh => {
    clearTimeout(timer);
    listeners.delete(answer);
    const body = codec.encode({ last: fresh.length ? fresh[fresh.length - 1].id : after, messages: fresh.map(each => each.message) });
    response.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Cache-Control': 'no-store' }).end(body);
  };
  const timer = setTimeout(() => finish([]), 20000);
  response.on('close', () => { clearTimeout(timer); listeners.delete(answer); });
  if (!answer()) listeners.add(answer);
}

class WebContents extends EventEmitter {
  constructor(window) { super(); this.window = window; }
  send(channel, ...args) { send(channel, args); }
  setWindowOpenHandler() {}
  isDestroyed() { return this.window.isDestroyed(); }
  getZoomFactor() { return this.zoom || 1; }
  // Settings' "Text and UI size": the page has the screen's width divided by it (page.js), so everything still fits
  setZoomFactor(zoom) {
    if (!(zoom >= 0.5 && zoom <= 3) || zoom === this.getZoomFactor()) return;
    this.zoom = zoom;
    send('orre:zoom', [zoom]);
  }
  openDevTools() {}
}
const windows = [];
class BrowserWindow extends EventEmitter {
  constructor(options = {}) { super(); this.options = options; this.webContents = new WebContents(this); windows.push(this); }
  static getAllWindows() { return windows.filter(each => !each.gone); }
  static fromWebContents(contents) { return contents?.window || windows[0] || null; }
  static getFocusedWindow() { return windows[0] || null; }
  isDestroyed() { return Boolean(this.gone); }
  loadFile(file) { this.file = file; host.say({ open: true }); return Promise.resolve(); }
  close() { if (this !== windows[0]) { this.gone = true; this.emit('closed'); } }   // the launcher's own window is the app
  destroy() { this.close(); }
}
for (const name of ['isFullScreen', 'isMinimized']) BrowserWindow.prototype[name] = () => false;
for (const name of ['isMaximized', 'isVisible', 'isFocused']) BrowserWindow.prototype[name] = () => true;
for (const name of ['show', 'hide', 'focus', 'restore', 'minimize', 'maximize', 'unmaximize', 'setFullScreen', 'setMenuBarVisibility', 'setTitle', 'setSize',
  'setMinimumSize', 'setBounds', 'center', 'flashFrame', 'setProgressBar', 'setAlwaysOnTop', 'setIcon', 'setOverlayIcon']) BrowserWindow.prototype[name] = () => {};
BrowserWindow.prototype.getBounds = () => ({ x: 0, y: 0, width: 1080, height: 760 });

// --- questions the page asks for the launcher (page.js draws them)
const asked = new Map();
let question = 0;
function ask(kind, options) {
  const id = ++question;
  return new Promise(resolve => {
    const about = { id, kind, ...options };
    asked.set(id, { about, resolve });
    send('orre:ask', [about]);
  });
}
// What the page asked for that is being done now: its `saved` is the file the player chose to save
const doing = new AsyncLocalStorage();
const extensionsOf = filters => [...new Set((filters || []).flatMap(each => each.extensions || []).map(each => each.toLowerCase()))];

// The files a player can choose: what is in the app's folder in Files.
function filesFor(extensions, folders) {
  const out = [], all = !extensions.length || extensions.every(each => each === '*'), wanted = new Set(extensions);
  const skip = new Set(['colo-port']);
  (function walk(directory, depth) {
    let entries;
    try { entries = fs.readdirSync(directory, { withFileTypes: true }); } catch (_) { return; }
    for (const entry of entries) {
      if (entry.name.startsWith('.') || (depth === 0 && skip.has(entry.name))) continue;
      const at = path.join(directory, entry.name);
      if (entry.isDirectory()) { if (folders) out.push({ path: at, name: path.relative(FILES, at), folder: true }); if (depth < 3) walk(at, depth + 1); continue; }
      const extension = path.extname(entry.name).slice(1).toLowerCase();
      if (folders || (!all && !wanted.has(extension))) continue;
      let size = 0;
      try { size = fs.statSync(at).size; } catch (_) { continue; }
      out.push({ path: at, name: path.relative(FILES, at), size });
    }
  })(FILES, 0);
  return out.sort((a, b) => a.name.localeCompare(b.name)).slice(0, 500);
}
// (a window may come first, as Electron has it)
const given = args => (args[0] instanceof BrowserWindow || !args[0] ? args[1] : args[0]) || {};
const dialog = {
  async showOpenDialog(...args) {
    const options = given(args), properties = options.properties || ['openFile'];
    const folders = properties.includes('openDirectory');
    const filters = (options.filters || []).filter(each => !each.extensions?.includes('*'));
    const extensions = extensionsOf(filters);
    const chosen = await ask('open', { title: options.title || (folders ? 'Choose a folder' : 'Choose a file'), many: properties.includes('multiSelections'), folders, extensions,
      files: filesFor(extensions, folders) });
    const inside = (chosen || []).filter(file => typeof file === 'string' && within(FILES, file));
    return inside.length ? { canceled: false, filePaths: inside } : { canceled: true, filePaths: [] };
  },
  async showSaveDialog(...args) {
    const options = given(args), name = path.basename(options.defaultPath || 'file');
    const kinds = (options.filters || []).filter(each => !each.extensions?.includes('*')).map(each => ({ name: each.name, extension: each.extensions[0] }));
    const chosen = await ask('save', { title: options.title || 'Save', name, kinds, android: ANDROID });
    const clean = typeof chosen === 'string' ? path.basename(chosen).replace(/[\\/:*?"<>|]/g, '').trim() : '';
    if (!clean || clean.startsWith('.')) return { canceled: true, filePath: undefined };
    const filePath = path.join(app.getPath('downloads'), clean), task = doing.getStore();
    if (task) task.saved = filePath;
    return { canceled: false, filePath };
  },
  async showMessageBox(...args) {
    const options = given(args), buttons = options.buttons?.length ? options.buttons : ['OK'];
    const chosen = await ask('message', { title: options.title || '', message: options.message || '', detail: options.detail || '', buttons, kind2: options.type || 'none',
      defaultId: options.defaultId ?? 0, cancelId: options.cancelId ?? buttons.length - 1, checkbox: options.checkboxLabel || '' });
    const response = Number.isInteger(chosen?.response) && buttons[chosen.response] !== undefined ? chosen.response : options.cancelId ?? buttons.length - 1;
    return { response, checkboxChecked: Boolean(chosen?.checked) };
  },
  showErrorBox(title, content) { ask('message', { title, message: content, detail: '', buttons: ['OK'], defaultId: 0, cancelId: 0, checkbox: '' }); }
};

// Where Files has it: some of the launcher's folders are links to ones there (start.js SHARED)
function shown(at) {
  if (within(FILES, at)) return at;
  const real = fs.realpathSync(at), base = fs.realpathSync(FILES);
  return within(base, real) ? path.join(FILES, path.relative(base, real)) : null;
}
function within(base, file) {
  const relative = path.relative(path.resolve(base), path.resolve(file));
  return relative === '' || (!path.isAbsolute(relative) && relative.split(path.sep)[0] !== '..');
}

// --- the rest
const shell = {
  async openExternal(url) { if (/^(https?|mailto):/i.test(url)) host.say({ url: String(url) }); },
  async openPath(at) {
    // text shows here; a folder opens in Files, when Files can see it
    let file;
    try {
      file = fs.statSync(at).isFile();
      if (file && /\.(txt|log|json|md)$/i.test(at)) { send('orre:text', [path.basename(at), fs.readFileSync(at, 'utf8').slice(0, 2_000_000)]); return ''; }
    } catch (_) { return 'That file is not there.'; }
    if (ANDROID && !file) send('orre:text', [path.basename(at), "Android doesn't let other apps open OrreDROID's own folder. To get a save out, use Export .gci file on the Saves tab: Android then asks where to keep it."]);
    else if (shown(at)) host.say({ files: shown(at) });
    else send('orre:text', ['On this phone', `${path.basename(at)} is inside the app, where the Files app can't show it.`]);
    return '';
  },
  showItemInFolder(at) {
    if (!ANDROID) return host.say({ files: within(FILES, at) ? path.dirname(at) : FILES });
    if (within(FILES, at) && fs.statSync(at, { throwIfNoEntry: false })?.isFile()) host.say({ files: at });
    else shell.openPath(at);
  },
  async trashItem(at) { await fs.promises.rm(at, { recursive: true, force: true }); }
};
const clipboard = {
  writeText(text) { host.say({ copy: String(text) }); },
  async readText() { return String(await ask('paste', {}) ?? ''); }
};
const screen = { getPrimaryDisplay: () => ({ scaleFactor: 1, size: { width: 1080, height: 760 }, workAreaSize: { width: 1080, height: 760 }, workArea: { x: 0, y: 0, width: 1080, height: 760 }, bounds: { x: 0, y: 0, width: 1080, height: 760 } }), on() {} };
const net = { fetch, isOnline: () => true };
const schemes = new Map();
const protocol = { registerSchemesAsPrivileged() {}, handle: (scheme, handler) => schemes.set(scheme, handler) };
// The launcher only reads sizes and pixels of PNGs it was given (png.js)
const nativeImage = require('./image');

// --- the web server
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.json': 'application/json', '.svg': 'image/svg+xml',
  '.png': 'image/png', '.jpg': 'image/jpeg', '.webp': 'image/webp', '.woff2': 'font/woff2', '.ttf': 'font/ttf', '.wav': 'audio/wav', '.mp3': 'audio/mpeg', '.ogg': 'audio/ogg', '.ico': 'image/x-icon' };
const STATIC = { src: path.join(LAUNCHER, 'src'), node_modules: path.join(LAUNCHER, 'node_modules'), assets: path.join(LAUNCHER, 'assets'), build: path.join(LAUNCHER, 'build'), phone: __dirname };
const PAGE_FILES = new Set(['codec.js', 'page.js', 'handheld.js', 'phone.css', 'preload.js']);

async function body(request, limit = 512 << 20) {
  const chunks = [];
  let size = 0;
  for await (const chunk of request) { if ((size += chunk.length) > limit) throw new Error('That is too big.'); chunks.push(chunk); }
  return Buffer.concat(chunks);
}

// index.html with the phone's own pieces first, and a content policy that lets the pages reach this server
const viewport = zoom => zoom === 1 ? 'width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover'
  : `initial-scale=${zoom}, minimum-scale=${zoom}, maximum-scale=${zoom}, user-scalable=no, viewport-fit=cover`;
function page() {
  const contents = windows[0]?.webContents;
  contents?.emit('did-finish-load');   // (the launcher sets its size then)
  const zoom = contents?.getZoomFactor() || 1;
  let html = fs.readFileSync(path.join(STATIC.src, 'index.html'), 'utf8');
  html = html.replace(/img-src 'self' data: colo-texture:/, "img-src 'self' data: blob:; connect-src 'self'; media-src 'self' blob: data:; worker-src 'self' blob:");
  html = html.replace(/<meta name="viewport"[^>]*>/, `<meta name="viewport" content="${viewport(zoom)}">`);
  html = words.reword('index.html', unlimited.page(html, STATIC.src), ANDROID);
  const first = html.indexOf('<script');
  return html.slice(0, first) + '<script src="/phone/codec.js"></script>\n  <script src="/phone/page.js"></script>\n  <script src="/phone/handheld.js"></script>\n  <script src="/phone/preload.js"></script>\n  ' + html.slice(first).replace('</head>', '  <link rel="stylesheet" href="/phone/phone.css">\n</head>');
}
// The preload script sees `require('electron')`: a function around it gives it page.js's
const preload = () => `(function (require, module, exports, process) {${fs.readFileSync(path.join(STATIC.src, 'preload.js'), 'utf8')}\n})(window.OrreRequire, { exports: {} }, {}, { platform: 'darwin' });`;

// What can take a minute: the phone's screen stays on meanwhile, as an app stops when the phone locks itself
const LONG = new Set(['launch-game', 'orre:pack-bring', 'orre:addon-bring', 'orre:bring-models', 'install-textures', 'install-model-textures']);   // (the HD packs are 2 to 4 GB)

async function serve(request, response) {
  const url = new URL(request.url, 'http://localhost');
  const cookie = /(?:^|;\s*)orre=([0-9A-Za-z]+)/.exec(request.headers.cookie || '')?.[1];
  const key = url.searchParams.get('key');
  // Only this app's own page: other apps on the phone can reach its local ports too
  if (key !== TOKEN && cookie !== TOKEN) return response.writeHead(403).end();
  if (request.headers.origin && request.headers.origin !== `http://${request.headers.host}`) return response.writeHead(403).end();
  const parts = url.pathname.split('/').filter(Boolean).map(decodeURIComponent);
  if (key === TOKEN && !parts.length) {
    url.searchParams.delete('key');
    return response.writeHead(302, { 'Set-Cookie': `orre=${TOKEN}; HttpOnly; SameSite=Strict; Path=/`, Location: `/src/index.html${url.search}` }).end();
  }
  const [top, ...rest] = parts;
  if (top === 'ipc' && request.method === 'POST') {
    const handler = handlers.get(rest[0]);
    let answer;
    const long = LONG.has(rest[0]);
    if (long) host.say({ awake: true });
    try {
      const args = codec.decode(await body(request));
      if (!handler) throw new Error(`No handler registered for '${rest[0]}'`);
      const window = windows[0];
      const task = {};
      answer = codec.encode({ ok: await doing.run(task, () => handler({ sender: window?.webContents }, ...args)) });
      // the app's folder is hidden from the rest of an Android device: its own save window puts the file where the player wants
      if (ANDROID && task.saved && fs.existsSync(task.saved)) host.say({ files: task.saved });
    } catch (error) { answer = codec.encode({ error: `Error invoking remote method '${rest[0]}': ${error?.name || 'Error'}: ${error?.message || error}` }); }
    finally { if (long) host.say({ awake: false }); }
    return response.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Cache-Control': 'no-store' }).end(answer);
  }
  if (top === 'events') {
    const after = url.searchParams.get('after');
    // a page that just opened starts from now, with any question still waiting
    if (after === null) {
      const waiting = [...asked.values()].map(each => codec.encode(['orre:ask', each.about]));
      return response.writeHead(200, { 'Cache-Control': 'no-store' }).end(codec.encode({ last: sequence, messages: waiting }));
    }
    return poll(Math.min(Number(after) || 0, sequence), response);
  }
  if (top === 'answer' && request.method === 'POST') {
    const { id, value } = codec.decode(await body(request));
    asked.get(id)?.resolve(value);
    asked.delete(id);
    return response.writeHead(204).end();
  }
  if (top === 'upload' && request.method === 'POST') {
    // a file chosen with the phone's own picker, kept in the app's folder
    const name = path.basename(rest[0] || '').replace(/[\\/:*?"<>|]/g, '').replace(/^\.+/, '') || 'file';
    const folder = /\.(iso|gcm)$/i.test(name) ? FILES : path.join(FILES, 'Imported');
    fs.mkdirSync(folder, { recursive: true });
    let target = path.join(folder, name);
    for (let n = 2; fs.existsSync(target); n++) target = path.join(folder, `${path.parse(name).name} ${n}${path.extname(name)}`);
    const part = `${target}.part`;
    try {
      await require('node:stream/promises').pipeline(request, fs.createWriteStream(part));
      const expected = Number(request.headers['content-length']);
      if (expected && fs.statSync(part).size !== expected) throw new Error('The file did not copy completely.');
      fs.renameSync(part, target);
    } catch (error) { fs.rmSync(part, { force: true }); return response.writeHead(500).end(error.message); }
    return response.writeHead(200, { 'Content-Type': 'application/json' }).end(JSON.stringify({ path: target }));
  }
  if (top === 'scheme') {
    const handler = schemes.get(rest[0]);
    const reply = handler && await handler({ url: `${rest[0]}://${rest.slice(1).map(encodeURIComponent).join('/')}`, method: 'GET' });
    if (!reply) return response.writeHead(404).end();
    const bytes = Buffer.from(await reply.arrayBuffer());
    return response.writeHead(reply.status, { 'Content-Type': reply.headers.get('content-type') || 'application/octet-stream', 'Cache-Control': 'no-cache' }).end(bytes);
  }
  if (request.method !== 'GET' && request.method !== 'HEAD') return response.writeHead(405).end();
  if (top === 'phone' && rest[0] === 'preload.js') return response.writeHead(200, { 'Content-Type': TYPES['.js'], 'Cache-Control': 'no-cache' }).end(preload());
  if (top === 'src' && rest.join('/') === 'index.html') return response.writeHead(200, { 'Content-Type': TYPES['.html'], 'Cache-Control': 'no-cache' }).end(page());
  if (top === 'src' && words.has(rest.join('/'))) return response.writeHead(200, { 'Content-Type': TYPES['.js'], 'Cache-Control': 'no-cache' })
    .end(words.reword(rest.join('/'), fs.readFileSync(path.join(STATIC.src, rest[0]), 'utf8'), ANDROID));
  const base = STATIC[top], file = base && path.join(base, ...rest);
  if (!file || !within(base, file) || (top === 'phone' && !PAGE_FILES.has(rest.join('/')))) return response.writeHead(404).end();
  let stat;
  try { stat = fs.statSync(file); } catch (_) { return response.writeHead(404).end(); }
  if (!stat.isFile()) return response.writeHead(404).end();
  response.writeHead(200, { 'Content-Type': TYPES[path.extname(file).toLowerCase()] || 'application/octet-stream', 'Content-Length': stat.size, 'Cache-Control': 'no-cache' });
  if (request.method === 'HEAD') return response.end();
  fs.createReadStream(file).on('error', () => response.destroy()).pipe(response);
}

let server = null, started = false, portNumber = Number(process.env.ORRE_PORT) || 0;
function listen() {
  return new Promise((resolve, reject) => {
    const next = http.createServer((request, response) => serve(request, response).catch(error => { console.error(error); if (!response.headersSent) response.writeHead(500); response.end(); }));
    next.requestTimeout = 0;   // a disc image can take minutes to copy
    next.once('error', reject);
    next.listen(portNumber, '127.0.0.1', () => { portNumber = next.address().port; server = next; resolve(); });
  });
}
// iOS takes the server's socket away while the app is in the background: open it again at the same port
async function reopen() {
  const old = server;
  if (old) { await new Promise(resolve => { old.close(resolve); old.closeAllConnections?.(); }); }
  for (let attempt = 0; attempt < 20; attempt++) {
    try { return await listen(); } catch (_) { await new Promise(resolve => setTimeout(resolve, 100)); }
  }
  console.error('the launcher could not open its page again');
}
let reopening = null;
host.on('active', () => { reopening ||= reopen().finally(() => { reopening = null; host.say({ ready: url() }); }); });
const url = () => `http://127.0.0.1:${portNumber}/?key=${TOKEN}`;
async function start() {
  // the same port each time, so what the pages keep in the browser is still theirs; another when something has it
  try { await listen(); } catch (error) { if (!portNumber) throw error; portNumber = 0; await listen(); }
  started = true;
  app.emit('ready');
  ready();
  host.say({ ready: url() });
}

module.exports = { app, BrowserWindow, ipcMain, dialog, shell, clipboard, net, screen, protocol, nativeImage, Response, start, send };
