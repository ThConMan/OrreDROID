'use strict';
// Orre Launcher's own main program (src/main.js, unchanged) inside OrreiOS. This sets up what it expects to find, and
// gives it stand-ins for what a phone lacks: Electron (electron.js), other programs, and parts of Node.
//   ORRE_LAUNCHER   Orre Launcher's folder, in the app
//   ORRE_GAMES      the games' own files the launcher reads, and games.json, in the app
//   ORRE_BINARIES   the folder with each game's compiled code, in the app
//   ORRE_FILES      the app's folder in Files (Documents)
//   ORRE_DATA       the launcher's own folder, which the player does not see
const fs = require('node:fs'), path = require('node:path'), Module = require('node:module');
const { EventEmitter } = require('node:events'), { PassThrough } = require('node:stream');
const { ORRE_LAUNCHER: LAUNCHER, ORRE_GAMES: GAMES, ORRE_BINARIES: BINARIES, ORRE_FILES: FILES, ORRE_DATA: DATA } = process.env;
const SRC = path.join(LAUNCHER, 'src');
const android = process.env.ORRE_ANDROID === '1';

// The launcher has a name for each system; the phone is nearest an Apple Silicon Mac (Metal, and the same folders)
Object.defineProperty(process, 'platform', { value: 'darwin' });
Object.defineProperty(process, 'arch', { value: 'arm64' });
process.resourcesPath ||= LAUNCHER;
process.env.XDG_DATA_HOME = FILES;    // saves, where the game has always kept them on the phone
process.env.XDG_STATE_HOME = FILES;   // crash reports
for (const folder of [DATA, FILES, path.join(DATA, 'temp')]) fs.mkdirSync(folder, { recursive: true });
process.env.TMPDIR = path.join(DATA, 'temp');
require('node:os').homedir = () => FILES;   // save backups: an app cannot write to the folder above its own

require('./polyfill');
process.on('unhandledRejection', error => console.error('unhandled:', error?.stack || error));
process.on('uncaughtException', error => console.error('uncaught:', error?.stack || error));

const host = require('./host');

// --- The launcher's pieces, as it finds them by name
const electronFile = path.join(__dirname, 'electron.js'), resolve = Module._resolveFilename;
Module._resolveFilename = function (request, ...rest) { return request === 'electron' ? electronFile : resolve.call(this, request, ...rest); };

const autosaves = require('./autosaves'), unlimited = require('./unlimited');
autosaves.teach(Module, path.join(SRC, 'saves.js'));   // (before anything of the launcher's is loaded)
unlimited.teach(Module, SRC);
require('./quick.js').teach(Module, SRC, path.join(DATA, 'names.json'));   // (the first page sooner)

// --- Other programs. A phone runs none: the game is part of the app, and the texture installer is textures.js.
const children = require('node:child_process');
const fake = new Map();
let nextPid = 900001;
class Child extends EventEmitter {
  constructor() { super(); this.stdout = new PassThrough(); this.stderr = new PassThrough(); this.stdin = null; this.exitCode = null; this.pid = nextPid++; fake.set(this.pid, this); }
  finish(code, signal = null) {
    if (this.done) return;
    this.done = true;
    this.exitCode = code; fake.delete(this.pid);
    this.stdout.end(); this.stderr.end();
    this.emit('exit', code, signal);
    setImmediate(() => this.emit('close', code, signal));
  }
  kill(signal = 'SIGTERM') { this.stopped?.(); this.finish(null, signal); return true; }
}
const { Worker } = require('node:worker_threads');
function textures(args) {
  const child = new Child(), worker = new Worker(path.join(__dirname, 'textures.js'), { workerData: { installTextures: args } });
  worker.on('message', message => {
    if (message.out) child.stdout.write(message.out);
    if (message.err) child.stderr.write(message.err);
    if (message.code !== undefined) child.finish(message.code);
  });
  worker.on('error', error => { child.stderr.write(`${error.stack}\n`); child.finish(1); });
  worker.on('exit', () => child.finish(1));
  child.stopped = () => worker.terminate();
  return child;
}
// The game takes over the app's screen, in this same process: the app sets these variables and calls it
let gameChild = null, gameId = null, paused = false, used = false;   // used: a game has run, and no other can until the app is opened again
function game(id, env) {
  if (used) throw new Error(android ? 'Close the current game before starting another.' : 'Open OrreiOS again to play.');
  used = true; gameId = id;
  const child = gameChild = new Child(), mine = {};
  child.pid = undefined;   // (the launcher notes a running game's number to find it again later: here it ends with the app)
  for (const [name, value] of Object.entries(env))
    if (/^(COLO|SMS)_/.test(name) && value !== undefined) mine[name] = String(value);
  // B+X+START would close the game for its launcher to start again; here that closes the app, as Close Game does
  delete mine.COLO_SOFT_RESET;
  mine.SMS_GX_BACKEND = android ? 'vulkan' : 'metal';
  if (!choices().autoSave) mine.COLO_AUTOSAVE = '0';
  for (const name of ['SMS_DISPLAY', 'SMS_FULLSCREEN', 'SMS_FULLSCREEN_TYPE', 'SMS_FULLSCREEN_MODE', 'COLO_BACKGROUND_INPUT']) delete mine[name];
  if (Number(mine.SMS_TEXTURE_PACK_MB) > 1200) mine.SMS_TEXTURE_PACK_MB = '1200';   // a phone stops an app that takes too much memory
  child.stopped = () => { if (paused) host.say({ over: true }); };
  host.say({ play: id, env: mine });
  return child;
}
// MENU in the game has it wait under the launcher. The pages show a way back to it, and Play closes the app once a game is over
const tell = () => { try { require('./electron').send('orre:game', [gameState()]); } catch (_) { /* not started yet */ } };
const gameState = () => ({ paused, used, id: gameId || '', name: gameId ? games.get(gameId).name : '' });
host.on('paused', () => { paused = true; tell(); });
host.on('resumed', () => { paused = false; tell(); });
// The game is over, and the app may be about to close with it: the launcher's own work after a game (a backup of the save) first
host.on('ended', message => {
  paused = false;
  if (android) used = false;
  tell();
  const done = () => setTimeout(() => host.say({ done: true }), 50);
  if (!gameChild || gameChild.done) return done();
  gameChild.once('close', done);
  gameChild.finish(Number(message.code) || 0);
});
function missing(command) {
  const child = new Child();
  child.pid = undefined;
  setImmediate(() => { child.emit('error', Object.assign(new Error(`spawn ${command} ENOENT`), { code: 'ENOENT', syscall: `spawn ${command}`, path: command })); child.finish(-2); });
  return child;
}
children.spawn = (command, args = [], options = {}) => {
  const name = path.basename(String(command)), script = path.basename(String(args[0] || ''));
  if (games.ids().some(id => games.get(id).executable === name)) return game(games.ids().find(id => games.get(id).executable === name), options.env || process.env);
  if (script === 'install-textures.py') return textures(args.slice(1).map(String));
  return missing(command);
};
children.execFile = (command, args, options, done) => {
  const back = [args, options, done].find(each => typeof each === 'function');
  setImmediate(() => back?.(Object.assign(new Error(`spawn ${command} ENOENT`), { code: 'ENOENT' }), '', ''));
  return missing(command).on('error', () => {});
};
children.execFileSync = children.spawnSync = command => { throw Object.assign(new Error(`spawn ${command} ENOENT`), { code: 'ENOENT' }); };
const kill = process.kill.bind(process);
process.kill = (pid, signal) => {
  const child = fake.get(Math.abs(pid));
  if (child) { if (signal !== 0) child.kill(signal); return true; }
  if (pid === undefined || Number.isNaN(pid) || Math.abs(pid) !== process.pid) throw Object.assign(new Error('kill ESRCH'), { code: 'ESRCH' });   // never another program
  return signal === 0 ? true : kill(pid, signal);
};

// --- The games' folders: what the launcher reads of a game's source, and its program
const games = require(path.join(SRC, 'games.js'));
const built = JSON.parse(fs.readFileSync(path.join(GAMES, 'games.json'), 'utf8'));   // { stamp, games: { colosseum: { version, binary } } }
function link(target, at, kind) {
  fs.rmSync(at, { recursive: kind !== 'file', force: true });
  fs.mkdirSync(path.dirname(at), { recursive: true });
  try { fs.symlinkSync(target, at, kind); }
  catch (error) { if (process.env.ORRE_FD) throw error; kind === 'file' ? fs.linkSync(target, at) : fs.symlinkSync(target, at, 'junction'); }   // (Windows, for the tests)
}
for (const id of games.ids()) {
  const root = games.checkoutPath(DATA, id), from = path.join(GAMES, id), stamp = path.join(root, '.orreios');
  if (!built.games[id]) continue;
  let have = null;
  try { have = fs.readFileSync(stamp, 'utf8'); } catch (_) { /* a new install */ }
  if (have !== built.stamp) {
    // (mods/, with the HD textures, stays)
    for (const name of fs.existsSync(root) ? fs.readdirSync(root) : []) if (name !== 'mods') fs.rmSync(path.join(root, name), { recursive: true, force: true });
    fs.cpSync(from, root, { recursive: true });
    fs.writeFileSync(stamp, built.stamp);
  }
  // the app's own folder moves with each update, so this is made again each time
  link(path.join(BINARIES, built.games[id].binary), path.join(root, 'build', games.get(id).executable), 'file');
}

// Folders the player adds files to are in the app's folder in Files, under the launcher's names for them
const SHARED = { 'custom-textures': 'Custom Textures', 'mods/pokemon': 'Pokemon Packs', languages: 'Languages', 'languages-xd': 'Languages XD', 'mods/music': 'Soundtrack', replays: 'Replays', ecards: 'e-Reader Cards' };
for (const [inside, name] of Object.entries(SHARED)) {
  const at = path.join(DATA, inside), shown = path.join(FILES, name);
  fs.mkdirSync(shown, { recursive: true });
  fs.mkdirSync(path.dirname(at), { recursive: true });
  let stat = null;
  try { stat = fs.lstatSync(at); } catch (_) { /* not yet */ }
  if (stat && !stat.isSymbolicLink()) { fs.cpSync(at, shown, { recursive: true, force: false }); fs.rmSync(at, { recursive: true, force: true }); }
  else if (stat) fs.unlinkSync(at);
  fs.symlinkSync(shown, at, process.env.ORRE_FD ? 'dir' : 'junction');
}

for (const id of games.ids()) fs.mkdirSync(path.join(FILES, 'Soundtrack', id), { recursive: true });   // (a game's songs are in a folder of its own)
for (const old of ['pokemon-packs', 'soundtrack']) {   // the links of before, which nothing read
  try { if (fs.lstatSync(path.join(DATA, old)).isSymbolicLink()) fs.unlinkSync(path.join(DATA, old)); } catch (_) { /* a new install */ }
}

// --- Preferences: this phone's defaults the first time, and file paths moved with the app's folders
const preferences = path.join(DATA, 'preferences.json'), placesFile = path.join(DATA, 'places.json');
let saved = null;
try { saved = JSON.parse(fs.readFileSync(preferences, 'utf8')); } catch (_) { /* the first run */ }
let places = null;
try { places = JSON.parse(fs.readFileSync(placesFile, 'utf8')); } catch (_) { /* the first run */ }
if (saved && places && (places.files !== FILES || places.data !== DATA)) {
  const move = value => {
    if (typeof value === 'string') {
      for (const [from, to] of [[places.files, FILES], [places.data, DATA]]) if (value === from || value.startsWith(from + path.sep)) return to + value.slice(from.length);
      return value;
    }
    if (Array.isArray(value)) return value.map(move);
    return value && typeof value === 'object' ? Object.fromEntries(Object.entries(value).map(([k, v]) => [k, move(v)])) : value;
  };
  saved = move(saved);
}
// (each save backup says which save it is of, by its place)
if (places && places.files !== FILES) {
  const backups = path.join(FILES, 'Colosseum Launcher Backups');
  for (const id of fs.existsSync(backups) ? fs.readdirSync(backups) : []) {
    const file = path.join(backups, id, 'manifest.json');
    try {
      const manifest = JSON.parse(fs.readFileSync(file, 'utf8'));
      if (!String(manifest.source).startsWith(places.files + path.sep)) continue;
      manifest.source = FILES + manifest.source.slice(places.files.length);
      fs.writeFileSync(`${file}.new`, JSON.stringify(manifest, null, 2));
      fs.renameSync(`${file}.new`, file);
    } catch (_) { /* not a backup */ }
  }
}
fs.writeFileSync(placesFile, JSON.stringify({ files: FILES, data: DATA }));
const first = !saved;
saved ||= { settings: {
  resolution: 2, anisotropic: 4, frameRate: 60, widescreen: 'auto',
  textures: false,          // a 1.9 GB download: the player's choice
  autoUpdate: false, discordPresence: false,
  shareUsage: false, offerLogReports: false   // the developer's servers are for their own launcher
} };
// a disc image put in the app's folder is found, as before there was a launcher
const port = require(path.join(SRC, 'port.js'));
saved.games ||= {};
for (const id of games.ids()) {
  const fields = id === games.DEFAULT ? saved : (saved.games[id] ||= {});
  if (fields.rom && fs.existsSync(fields.rom)) continue;
  for (const name of fs.readdirSync(FILES)) {
    if (!/\.(iso|gcm)$/i.test(name)) continue;
    try { fields.rom = port.validateRom(path.join(FILES, name), id); break; } catch (_) { /* not this game's */ }
  }
}
// a new install has nothing that is "new since the last version"
if (first) saved.changelogSeen = JSON.parse(fs.readFileSync(path.join(LAUNCHER, 'package.json'), 'utf8')).version;
// the game is built in: there is no setup to go through
saved.completedSetup = true;
for (const id of games.ids()) if (id !== games.DEFAULT) saved.games[id].completedSetup = Boolean(built.games[id]);
saved.pbrDisc = saved.usumRom = '';   // (nothing here can make models from them: models.js)
delete saved.repo; delete saved.installRoot; delete saved.previousInstall; delete saved.gameSource;
for (const id of games.ids()) if (id !== games.DEFAULT) for (const key of ['repo', 'installRoot', 'previousInstall', 'gameSource']) delete saved.games[id][key];
fs.writeFileSync(`${preferences}.tmp`, JSON.stringify(saved, null, 2), { mode: 0o600 });
fs.renameSync(`${preferences}.tmp`, preferences);

// --- No build tools and no builds: the games come with the app
const buildTools = require(path.join(SRC, 'build-tools.js')), version = require(path.join(SRC, 'game-version.js'));
// (appleReady: the launcher believes it is on a Mac, and a Mac's tools must have Apple's part before HD setup goes on)
const toolsReady = () => ({ ready: true, mode: 'own', checked: true, appleReady: true, requirements: [] });
Object.assign(buildTools, { check: async () => toolsReady(), status: toolsReady, missingTools: () => [], environment: (_data, base = process.env) => ({ ...base }),
  environmentAtRoot: (_root, base = process.env) => ({ ...base }) });
const release = id => games.get(id).release;
// (the launcher pins its last release's game; the app has the one it was made with: ios_launcher.py)
for (const id of games.ids()) if (built.games[id]?.version) Object.assign(release(id), { version: built.games[id].version, commit: built.games[id].commit });
Object.assign(version, {
  isCurrent: (root, source) => fs.existsSync(port.binaryPath(root, process.platform, games.ofSource(source || release(games.DEFAULT)).id)),
  matchesSource: () => true, toolRoot: () => null, recoverBuild: () => false,
  installed: (_root, id = games.DEFAULT) => built.games[id] ? { gameVersion: release(id).version, toolVersion: 'OrreiOS', commit: release(id).commit } : null
});
port.buildCommand = (_root, _platform, _env, id) => { throw new Error(`${games.get(id).name} isn't in this version of OrreiOS.`); };

// --- Auto saves (autosaves.js), and how the screen is held (the app reads screen.json too, before this has started)
const choicesFile = path.join(DATA, 'orreios.json'), screenFile = path.join(DATA, 'screen.json');
const readJson = file => { try { return JSON.parse(fs.readFileSync(file, 'utf8')) || {}; } catch (_) { return {}; } };
const writeJson = (file, value) => { fs.writeFileSync(`${file}.new`, JSON.stringify(value)); fs.renameSync(`${file}.new`, file); };
const choices = () => ({ autoSave: true, ...readJson(choicesFile) });
const saves = require(path.join(SRC, 'saves.js')), { listSlots, deleteSlot } = saves;
const playing = () => Boolean(gameChild && !gameChild.done);   // (the game has the cards then)
saves.listSlots = (env, platform, id = games.DEFAULT) => {
  const auto = autosaves.of(id);
  if (!playing()) for (const { directory } of auto.cards(saves.gameCardsDirectory(env, platform, id))) {
    const toBackups = card => auto.backUpDamaged(card, saves, saves.backupRoot(env, platform));
    try { toBackups(directory); if (auto.promote(directory, toBackups)) console.log(`${path.basename(directory)}: its newest auto save is its save now`); }
    catch (error) { console.error(`${path.basename(directory)}: ${error.message}`); }
  }
  return listSlots(env, platform, id);
};
saves.deleteSlot = (slot, env = process.env, platform = process.platform, id = games.DEFAULT, backups = saves.backupRoot(env, platform)) => {
  const back = autosaves.of(id).putAway(saves.slotDirectory(env, platform, id, slot), backups);
  try { return deleteSlot(slot, env, platform, id, backups); } catch (error) { back(); throw error; }
};
const { titleCase } = require(path.join(SRC, 'presence.js'));
// the places the games shorten to fit their save screens, as the launcher writes them
const PLACES = { 'PYRITE BLDG': 'Pyrite Building', "MIROR'S HIDEOUT": "Miror B.'s Hideout", 'FRONT OF LAB': 'Outside the Lab', 'REALGAMTWR DOME': 'Realgam Tower Dome',
  'REALGAMTWR LOBBY': 'Realgam Tower Lobby', 'MT.BTL COLOSSEUM': 'Mt. Battle Colosseum',
  'POKéMON HQ LAB': 'Pokémon HQ Lab', ROCK: 'Rock Poké Spot', OASIS: 'Oasis Poké Spot', CAVE: 'Cave Poké Spot' };
const placeName = place => PLACES[place] || titleCase(place);
// One game's auto saves, for the page; every request names the game, as both have a save 1
const known = id => { if (!games.ids().includes(id)) throw new Error(`There is no game ${id}.`); return id; };
const cardOf = (id, slot) => saves.slotDirectory(process.env, process.platform, known(id), slot);
function autoState(id) {
  const cards = autosaves.of(known(id)).cards(saves.gameCardsDirectory(process.env, process.platform, id));
  return { game: id, on: choices().autoSave, playing: playing(), damaged: cards.filter(({ directory }) => fs.existsSync(path.join(directory, 'damaged'))).map(({ slot }) => slot),
    list: cards.flatMap(({ slot, directory }) => autosaves.of(id).list(directory).map(each => ({ slot, ...each, place: each.place ? placeName(each.place) : '' }))).sort((a, b) => b.savedAt - a.savedAt) };
}

// --- The game under the launcher, and the one to start when the app is next opened (page.js)
const nextFile = path.join(DATA, 'play-next.json');
let playNext = false;
try { playNext = Date.now() - JSON.parse(fs.readFileSync(nextFile, 'utf8')).at < 10 * 60000; } catch (_) { /* none */ }
fs.rmSync(nextFile, { force: true });
const { ipcMain } = require('./electron');
ipcMain.handle('orre:game', () => { const answer = { ...gameState(), playNext }; playNext = false; return answer; });
ipcMain.handle('orre:back', () => { if (paused) host.say({ back: true }); });
ipcMain.handle('orre:over', () => { if (paused) host.say({ over: true }); });
ipcMain.handle('orre:close', async () => {
  if (gameChild && !gameChild.done) return;
  fs.writeFileSync(nextFile, JSON.stringify({ at: Date.now() }));
  host.say({ close: true });
});

ipcMain.handle('orre:autosaves', (_event, id) => { saves.listSlots(process.env, process.platform, known(id)); return autoState(id); });   // (makes saves of what can be, first)
ipcMain.handle('orre:autosaves-on', (_event, id, on) => { writeJson(choicesFile, { ...choices(), autoSave: Boolean(on) }); return autoState(id); });   // (for both games)
ipcMain.handle('orre:autosave-keep', (_event, id, slot, name) => {
  if (playing()) throw new Error('End the game first, then keep it.');   // (it may be about to start a new save in the same place)
  const free = saves.freeSlot(process.env, process.platform, known(id));
  autosaves.of(id).keep(cardOf(id, slot), name, cardOf(id, free));
  return { ...autoState(id), kept: free };
});
ipcMain.handle('orre:autosave-delete', (_event, id, slot, name) => { autosaves.of(known(id)).remove(cardOf(id, slot), name); return autoState(id); });
const SCREENS = ['auto', 'upright', 'sideways'], screen = () => { const { screen: way } = readJson(screenFile); return SCREENS.includes(way) ? way : 'auto'; };
ipcMain.handle('orre:screen', (_event, way) => {
  if (SCREENS.includes(way)) { writeJson(screenFile, { screen: way }); host.say({ screen: way }); }
  return screen();
});

// --- Where the player's folder is kept, on Android: the phone or a card (the app moves it, Storage.java)
const placesNow = () => { try { return JSON.parse(process.env.ORRE_PLACES || 'null'); } catch (_) { return null; } };
function sizeOf(folder) {
  let total = 0;
  for (const name of fs.existsSync(folder) ? fs.readdirSync(folder) : []) {
    const at = path.join(folder, name), stat = fs.lstatSync(at);
    if (stat.isDirectory()) total += sizeOf(at); else if (stat.isFile()) total += stat.size;
  }
  return total;
}
ipcMain.handle('orre:storage', () => {
  const places = android && placesNow();
  if (!places) return null;
  const used = sizeOf(FILES);
  return { used, places: places.map(({ id, name, folder, here }) => {
    let free = null;
    try { const room = fs.statfsSync(path.dirname(folder)); free = room.bavail * room.bsize; } catch (_) { /* gone since */ }
    return { id, name, here, free };
  }) };
});
// --- Which graphics driver the games use, on an Android device with a Qualcomm chip (Driver.java has the files' meaning)
const drivers = require('./drivers');
const MAKER = process.env.ORRE_MAKER || '';
const driverFile = name => path.join(process.env.ORRE_DRIVER, name);
const readDriver = name => { try { return fs.readFileSync(driverFile(name), 'utf8').trim(); } catch (_) { return ''; } };
const gameOver = what => { if (gameChild && !gameChild.done) throw new Error(`End the game first, then ${what}.`); };
let chip = 0;   // the Adreno's number, as the page's own drawing tells it
function driverNow() {
  const added = [];
  for (const id of fs.existsSync(driverFile('added')) ? fs.readdirSync(driverFile('added')) : []) {
    try { added.push({ id, name: drivers.LIST.find(each => each.id === id)?.name || String(JSON.parse(readDriver(path.join('added', id, 'meta.json'))).name) }); } catch (_) { /* not whole */ }
  }
  const said = readDriver('choice'), usual = process.env.ORRE_DRIVER_USUAL;
  const choice = ['turnip', 'own'].includes(said) || added.some(({ id }) => said === `added:${id}`) ? said : 'auto';
  const name = way => way === 'auto' ? name(usual) : way === 'own' ? "your device's own" : way === 'turnip' ? 'Turnip' : added.find(({ id }) => way === `added:${id}`)?.name || 'That driver';
  return { choice, usual, added, failed: readDriver('state').startsWith('failed'), name: name(choice), newest: chip >= 800, chip,
    ready: drivers.forChip(chip, MAKER).filter(({ id }) => !added.some(each => each.id === id)).map(({ id, name, about, size }) => ({ id, name, about, size })) };
}
function useDriver(way) {
  fs.writeFileSync(driverFile('choice'), way);
  if (!gameChild || gameChild.done) for (const name of ['state', 'closed']) fs.rmSync(driverFile(name), { force: true });   // picked again: try it again
}
ipcMain.handle('orre:driver', (_event, pick, drawing) => {
  if (!android || !process.env.ORRE_DRIVER) return null;
  if (drawing) chip = drivers.chipOf(drawing);
  const { added } = driverNow();
  if (['auto', 'turnip', 'own'].includes(pick) || added.some(({ id }) => pick === `added:${id}`)) {
    useDriver(pick);
    fs.rmSync(driverFile('trial.json'), { force: true });
  }
  return driverNow();
});
ipcMain.handle('orre:driver-add', () => {
  if (!android || !process.env.ORRE_DRIVER) throw new Error('This device has no other driver to use.');
  gameOver('add a driver');
  host.say({ driver: true });
  return true;
});
// One from the list: downloaded here, and unpacked by the app as one the player picks is (DriverPackage.java)
let unpacked = null;
async function getDriver(id) {
  const one = drivers.LIST.find(each => each.id === id);
  if (!one || !process.env.ORRE_DRIVER) throw new Error("That driver isn't there now.");
  if (driverNow().added.some(each => each.id === id)) return;
  if (unpacked) throw new Error('Another driver is on its way.');
  unpacked = () => {};
  try {
    const file = await drivers.get(one.url, driverFile('download.zip'), one);
    await new Promise((resolve, reject) => {
      const late = setTimeout(() => reject(new Error('Unpacking the driver took too long.')), 30000);
      unpacked = ({ failed }) => { clearTimeout(late); failed ? reject(new Error(failed)) : resolve(); };
      host.say({ driverFile: file });
    });
  } finally { unpacked = null; fs.rmSync(driverFile('download.zip'), { force: true }); }
}
ipcMain.handle('orre:driver-get', async (_event, id) => {
  gameOver('change the driver');
  await getDriver(String(id));
  useDriver(`added:${id}`);
  fs.rmSync(driverFile('trial.json'), { force: true });
  return true;
});
// Trying them one after another. trial.json: what is wrong, what was used before, what has been tried, and whether the
// game has run since
const readTrial = () => { try { return JSON.parse(readDriver('trial.json')); } catch (_) { return null; } };
const keepTrial = trial => fs.writeFileSync(driverFile('trial.json'), JSON.stringify(trial));
async function tryNext(trial) {
  gameOver('try another driver');
  const now = driverNow(), using = now.choice === 'auto' ? now.usual : now.choice;
  const next = drivers.order(trial.wrong, chip, MAKER).find(way => way !== using && !trial.tried.includes(way));
  if (!next) {
    useDriver(trial.before);
    fs.rmSync(driverFile('trial.json'), { force: true });
    return null;
  }
  if (next.startsWith('added:')) await getDriver(next.slice(6));
  useDriver(next);
  keepTrial({ ...trial, tried: [...trial.tried, next], played: false });
  return driverNow().name;
}
ipcMain.handle('orre:driver-try', (_event, wrong) => {
  if (!process.env.ORRE_DRIVER) throw new Error('This device has no other driver to use.');
  const now = driverNow();
  return tryNext({ wrong: String(wrong), before: now.choice, tried: [now.choice === 'auto' ? now.usual : now.choice] });
});
// Is it time to ask whether it helped?
ipcMain.handle('orre:driver-ask', () => {
  const trial = process.env.ORRE_DRIVER ? readTrial() : null;
  if (!trial || playing() || !(trial.played || readDriver('state'))) return null;
  const { name, failed } = driverNow();
  return { name, failed };
});
ipcMain.handle('orre:driver-answer', async (_event, how) => {
  const trial = readTrial();
  if (!trial) return null;
  if (how === 'next') return tryNext(trial);
  if (how === 'back') useDriver(trial.before);
  fs.rmSync(driverFile('trial.json'), { force: true });
  return null;
});
host.on('ended', () => {
  const trial = process.env.ORRE_DRIVER ? readTrial() : null;
  if (!trial) return;
  keepTrial({ ...trial, played: true });
  setTimeout(() => require('./electron').send('orre:driver-ask', []), 600);   // (the game's own end is dealt with first)
});
ipcMain.handle('orre:driver-remove', (_event, id) => {
  const folder = process.env.ORRE_DRIVER;
  if (!android || !folder || !/^[0-9a-f]{16}$/.test(String(id))) throw new Error("That driver isn't there now.");
  if (gameChild && !gameChild.done) throw new Error('End the game first, then remove it.');
  const choice = path.join(folder, 'choice');
  if (fs.existsSync(choice) && fs.readFileSync(choice, 'utf8').trim() === `added:${id}`) for (const name of ['choice', 'state', 'closed', 'trial.json']) fs.rmSync(path.join(folder, name), { force: true });
  fs.rmSync(path.join(folder, 'added', id), { recursive: true, force: true });
  return true;
});
host.on('driver', message => {
  if (unpacked) return unpacked(message);
  try { require('./electron').send('orre:driver-added', [message]); } catch (_) { /* not started */ }
});
// --- A new version of the app on its GitHub releases page: a quiet Update tab on the page (page.js). On Android the
// app downloads it and Android's installer asks to confirm (Updater.java); on an iPhone the page opens the release.
const APP_VERSION = process.env.ORRE_APP_VERSION || '';
const RELEASES = android ? 'ThConMan/OrreDROID' : 'ThConMan/OrreiOS';
let appRelease = null;
const newer = (a, b) => {   // is version a after version b ("0.10" after "0.9")
  const x = String(a).replace(/^v/, '').split(/[.-]/).map(Number), y = String(b).replace(/^v/, '').split(/[.-]/).map(Number);
  for (let i = 0; i < Math.max(x.length, y.length); i++) {
    const p = Number.isFinite(x[i]) ? x[i] : 0, q = Number.isFinite(y[i]) ? y[i] : 0;
    if (p !== q) return p > q;
  }
  return false;
};
function checkRelease() {
  if (!APP_VERSION) return;
  const request = require('node:https').get(`https://api.github.com/repos/${RELEASES}/releases/latest`,
    { headers: { 'User-Agent': android ? 'OrreDROID' : 'OrreiOS', Accept: 'application/vnd.github+json' }, timeout: 15000 }, response => {
      let text = '';
      response.setEncoding('utf8');
      response.on('data', part => { if (text.length < 2e6) text += part; });
      response.on('end', () => {
        try {
          const release = JSON.parse(text);
          if (response.statusCode !== 200 || release.draft || release.prerelease || !newer(release.tag_name, APP_VERSION)) return;
          const apk = (release.assets || []).find(asset => /\.apk$/i.test(asset.name));
          if (android && !apk) return;
          appRelease = { version: String(release.tag_name).replace(/^v/, ''), now: APP_VERSION, notes: String(release.body || '').slice(0, 4000),
            page: release.html_url, apk: apk ? apk.browser_download_url : null, size: apk ? apk.size : null };
          require('./electron').send('orre:app-update', [appRelease]);
        } catch (_) { /* not an answer: next time the app opens */ }
      });
    });
  request.on('timeout', () => request.destroy());
  request.on('error', () => {});   // offline: nothing to show
}
setTimeout(checkRelease, 4000);
ipcMain.handle('orre:app-update', () => appRelease);
ipcMain.handle('orre:app-update-install', () => {
  if (!appRelease) throw new Error('There is no update to get.');
  if (gameChild && !gameChild.done) throw new Error('End the game first, then update.');
  if (android) host.say({ install: appRelease.apk });
  else host.say({ url: appRelease.page });
  return true;
});
host.on('update', message => { try { require('./electron').send('orre:app-update-progress', [message]); } catch (_) { /* not started */ } });

// A problem report: the app writes it (Report.java), where the player chooses or to a file here that problem.js sends
let gathering = null;
function gather() {
  gathering ||= new Promise((resolve, reject) => {
    const late = setTimeout(() => done({ failed: 'Making the report took too long.' }), 30000);
    const done = ({ file, failed }) => {
      clearTimeout(late); host.off('reported', done); gathering = null;
      if (failed) return reject(new Error(failed));
      try { resolve(fs.readFileSync(file, 'utf8')); } catch (error) { reject(error); } finally { fs.rmSync(file, { force: true }); }
    };
    host.on('reported', done);
    host.say({ gather: true });
  });
  return gathering;
}
ipcMain.handle('orre:report-send', async (_event, about) => {
  if (!android) throw new Error('Reports are made on Android.');
  const said = String(about?.said || '').trim(), who = String(about?.who || '').trim();
  if (!said) throw new Error('Say what went wrong first.');
  const sent = await require('./problem').send({ app: 'OrreDROID', version: APP_VERSION, said, who, files: Number(about?.files) || 0, text: await gather() });
  if (sent.key) talks.keep(sent.id, sent.key, said);
  return sent;
});
// What was said about the reports sent from here (talks.js). Looked at when the launcher opens and when the page asks,
// but not while a game is on the screen
const talks = require('./talks')(process.env.ORRE_DATA, require('./problem'));
const lookAtTalks = () => talks.refresh().then(() => require('./electron').send('orre:talks', [talks.list()])).catch(() => {});   // offline: next time
setTimeout(lookAtTalks, 5000);
ipcMain.handle('orre:talks', (_event, look) => { if (look && (paused || !playing())) lookAtTalks(); return talks.list(); });
// What was typed there and not sent yet
const TYPED = path.join(process.env.ORRE_DATA, 'typed.json');
ipcMain.handle('orre:typed', (_event, now) => {
  if (!now) { try { return JSON.parse(fs.readFileSync(TYPED, 'utf8')); } catch (_) { return {}; } }
  fs.writeFileSync(`${TYPED}.new`, JSON.stringify(Object.fromEntries(Object.entries(now).filter(([, text]) => text))), { mode: 0o600 });
  fs.renameSync(`${TYPED}.new`, TYPED);
  return true;
});
ipcMain.handle('orre:talk-live', async (_event, id, typing) => { const now = await talks.live(String(id), typing === true); return now.changed ? { ...now, list: talks.list() } : now; });
ipcMain.handle('orre:talk-read', (_event, id) => { talks.read(String(id)); return talks.list(); });
ipcMain.handle('orre:talk-answer', async (_event, id, text) => { await talks.answer(String(id), String(text)); return talks.list(); });
ipcMain.handle('orre:report-file', (_event, { id, key, bytes }) => require('./problem').sendFile({ app: 'OrreDROID', id: String(id), key: String(key || ''), bytes }));
ipcMain.handle('orre:report', () => {
  if (!android) throw new Error('Reports are made on Android.');
  host.say({ report: true });
  return true;
});
ipcMain.handle('orre:storage-move', (_event, id) => {
  if (!android) throw new Error('There is nowhere else to keep them here.');
  if (gameChild && !gameChild.done) throw new Error('End the game first, then move them.');
  if (bringing) throw new Error('Wait for the models to finish unpacking first.');
  const place = (placesNow() || []).find(each => each.id === id);
  if (!place) throw new Error("That place isn't there now.");
  if (!place.here) host.say({ storage: id });
  return true;
});

// --- Battle Revolution's and the 3DS games' models: made on a computer, and copied here (models.js)
const electron = require('./electron'), models = require('./models');
port.pbrModelsScript = port.usumModelsScript = port.itemIconsScript = port.walksScript = () => path.join(DATA, 'not-on-a-phone.py');   // so nothing offers to make them
const kept = require('./kept'), packsFile = path.join(SRC, 'pokemon-packs.js');
const PICTURES = `pictures-${JSON.parse(fs.readFileSync(path.join(LAUNCHER, 'package.json'), 'utf8')).version}.bin`;
const openKept = () => { try { kept.open(path.join(DATA, 'kept', PICTURES)); } catch (error) { console.error(`the kept pictures: ${error.message}`); } };
openKept();
kept.teach(Module, packsFile);
models.lighten(require(path.join(SRC, 'pokemon-packs.js')), DATA);
electron.ipcMain.handle('orre:models', () => models.state(DATA));
let bringing = false;
electron.ipcMain.handle('orre:bring-models', async () => {
  if (bringing) throw new Error('The models are being unpacked already.');
  const { filePaths } = await electron.dialog.showOpenDialog({ title: 'Choose your models file', filters: [{ name: 'Models', extensions: ['zip'] }] });
  if (!filePaths.length) return null;
  bringing = true;
  try {
    kept.close();   // (the zip has that file too, with the models' pictures done)
    await models.bring(filePaths[0], DATA, part => electron.send('orre:models-part', [part]));
    // the copy made for this is half a gigabyte nobody needs now; a zip the player put in the app's folder is theirs
    if (path.dirname(filePaths[0]) === path.join(FILES, 'Imported')) fs.rmSync(filePaths[0], { force: true });
    return models.state(DATA);
  } finally { bringing = false; openKept(); }
});
require('./addons').setup({ electron, files: FILES, android: android, roots: { textures: path.join(FILES, 'Custom Textures'), languages: path.join(FILES, 'Languages'), languagesXd: path.join(FILES, 'Languages XD') } });
require('./packs').setup({ electron, host, root: path.join(FILES, 'Pokemon Packs'), files: FILES, android });
// The walks of the Pokemon that follows the player are made here, once each: by a thread or two, not one a core, and by
// one while a game plays, which has the phone's speed first
const walkPool = require(path.join(SRC, 'walk-pool.js')), { keepParallel } = walkPool;
walkPool.keepParallel = options => keepParallel({ ...options, workerCount: playing() ? 1 : Math.min(2, Math.max(1, require('node:os').cpus().length - 2)) });
require('./whatsnew').setup({ ipcMain: electron.ipcMain, net: electron.net, LAUNCHER, DATA, SRC, first });
require(path.join(SRC, 'main.js'));
electron.start().then(() => console.log(`launcher started${first ? ' (first run)' : ''}`), error => { console.error(error); host.say({ failed: error.message }); });
