'use strict';
// Pokemon packs brought from a zip (Import pack in the Pokedex), listed and removed. The launcher itself reads them, from
// a folder a pack and one in it a Pokemon (src/pokemon-packs.js). Zips come packed at any depth: the pack's folder, what
// is in it, one Pokemon's folder, or all of mods/pokemon.
const fs = require('node:fs'), path = require('node:path');
const zip = require('./zip');
const ENTRY = 'pokemon.json', ABOUT = 'pack.json', WHAT = "pack's zip";
const WANTED = /\.(json|pkx|png|wav|txt|md)$/i, LARGEST = 8 << 20, MOST = 1 << 30;   // (a model is 8 MB at most)
const stop = message => new Error(message);

// A folder name the launcher takes: letters, numbers, - and _ (its FOLDER)
const folderName = (name, or) => String(name).normalize('NFKD').replace(/[^\w -]/g, '').trim().replace(/ +/g, '-').replace(/^[-_]+/, '').slice(0, 48) || or;

// What a zip holds: pack's folder -> [{ entry, to }]. `called` names a pack the zip has no folder for
function plan(entries, called) {
  const files = entries.map(entry => ({ entry, parts: entry.name.replace(/\\/g, '/').split('/').filter(part => part && part !== '.') }))
    .filter(({ entry, parts }) => parts.length && !/[\\/]$/.test(entry.name) && !parts.some(part => part === '..' || part === '__MACOSX' || part.startsWith('.')));
  const inside = (parts, folder) => parts.length > folder.length && folder.every((part, i) => parts[i] === part);
  const packs = new Map(), taken = new Map();
  const own = (used, name, key) => {   // two folders whose names come to the same get a number
    if (used.has(key)) return used.get(key);
    const names = new Set([...used.values()].map(each => each.toLowerCase()));
    let made = name;
    for (let n = 2; names.has(made.toLowerCase()); n++) made = `${name.slice(0, 44)}-${n}`;
    used.set(key, made);
    return made;
  };
  const inPack = new Map();
  for (const { parts } of files.filter(each => each.parts.at(-1).toLowerCase() === ENTRY)) {
    const pokemon = parts.slice(0, -1), above = pokemon.slice(0, -1), key = JSON.stringify(above);
    const pack = own(taken, folderName(above.at(-1) ?? called, 'pack'), key);
    if (!packs.has(pack)) {
      packs.set(pack, []);
      inPack.set(pack, new Map());
      const about = files.find(each => each.parts.length === above.length + 1 && inside(each.parts, above) && each.parts.at(-1).toLowerCase() === ABOUT);
      if (about) packs.get(pack).push({ entry: about.entry, to: [ABOUT] });
    }
    const folder = own(inPack.get(pack), folderName(pokemon.at(-1) ?? called, 'pokemon'), JSON.stringify(pokemon));
    for (const each of files) {
      const rest = each.parts.slice(pokemon.length);
      if (!inside(each.parts, pokemon) || !WANTED.test(rest.at(-1)) || rest.length > 2 || (!pokemon.length && rest.length > 1)) continue;
      if (rest.length === 2 && files.some(other => other.parts.length === each.parts.length && other.parts.at(-1).toLowerCase() === ENTRY && other.parts.at(-2) === rest[0])) continue;
      packs.get(pack).push({ entry: each.entry, to: [folder, ...rest.map(part => /^[\w. -]+$/.test(part) ? part.toLowerCase() : '')] });
    }
  }
  for (const list of packs.values()) for (const { entry, to } of list) {
    if (to.some(part => !part)) throw stop(`${path.basename(entry.name)} has a name that can't be used here.`);
    if (entry.size > LARGEST || entry.packed > LARGEST) throw stop(`${path.basename(entry.name)} is too big. A pack's files are 8 MB at most.`);
  }
  return packs;
}

const about = folder => { try { return JSON.parse(fs.readFileSync(path.join(folder, ABOUT), 'utf8').replace(/^\uFEFF/, '')); } catch (_) { return null; } };
function pokemonOf(folder) {
  return fs.readdirSync(folder, { withFileTypes: true }).filter(each => each.isDirectory() && fs.existsSync(path.join(folder, each.name, ENTRY))).map(each => {
    try { return String(JSON.parse(fs.readFileSync(path.join(folder, each.name, ENTRY), 'utf8').replace(/^\uFEFF/, '')).name || each.name); } catch (_) { return each.name; }
  });
}
function list(root) {
  return (fs.existsSync(root) ? fs.readdirSync(root, { withFileTypes: true }) : []).filter(each => each.isDirectory() && !each.name.startsWith('.')).map(({ name }) => {
    const said = about(path.join(root, name))?.name;
    return { folder: name, name: typeof said === 'string' && said.trim() ? said.trim().slice(0, 80) : name, pokemon: pokemonOf(path.join(root, name)) };
  }).sort((a, b) => a.name.localeCompare(b.name));
}

// Unpacks `file` beside the packs, and moves each pack into place once all of it is there. `replace(names)` is asked
// before a pack goes over one of the same name. null if the answer is no
async function bring(file, root, replace) {
  const fd = fs.openSync(file, 'r'), work = path.join(path.dirname(root), '.orre-pack');
  try {
    const packs = plan(zip.entries(fd, WHAT), path.parse(file).name);
    if (!packs.size) throw stop("There's no Pokémon in that zip. Each Pokémon of a pack has a folder with a pokemon.json in it.");
    if ([...packs.values()].flat().reduce((sum, { entry }) => sum + entry.size, 0) > MOST) throw stop('That pack is too big.');
    fs.mkdirSync(root, { recursive: true });
    const have = new Map(fs.readdirSync(root).map(name => [name.toLowerCase(), name]));
    const over = [...packs.keys()].filter(name => have.has(name.toLowerCase()));
    if (over.length && !await replace(over)) return null;
    fs.rmSync(work, { recursive: true, force: true });
    for (const [name, files] of packs) for (const { entry, to } of files) {
      const target = path.join(work, 'new', name, ...to);
      fs.mkdirSync(path.dirname(target), { recursive: true });
      try { await zip.unpack(fd, entry, target, WHAT); }
      catch (error) { throw error.code === 'ENOSPC' ? stop("There isn't enough free space for that pack.") : error.said ? error : stop("The pack's zip is damaged, or has a password."); }
    }
    fs.mkdirSync(path.join(work, 'old'), { recursive: true });
    for (const name of packs.keys()) {
      const old = have.get(name.toLowerCase()), kept = old && path.join(work, 'old', old);
      if (old) fs.renameSync(path.join(root, old), kept);
      try { fs.renameSync(path.join(work, 'new', name), path.join(root, name)); }
      catch (error) { if (old) fs.renameSync(kept, path.join(root, old)); throw error; }
    }
    return list(root).filter(each => packs.has(each.folder));
  } finally {
    fs.closeSync(fd);
    fs.rmSync(work, { recursive: true, force: true });
  }
}

function remove(root, folder) {
  if (!list(root).some(each => each.folder === folder)) throw stop("That pack isn't there now.");
  fs.rmSync(path.join(root, folder), { recursive: true, force: true });
}

// A pack as a zip, nothing pressed: how one made here (Make a pack) leaves an Android device, whose Files can't see it
const CRC = Uint32Array.from({ length: 256 }, (_, n) => { for (let i = 0; i < 8; i++) n = n & 1 ? 0xEDB88320 ^ (n >>> 1) : n >>> 1; return n; });
const crcOf = data => { let crc = -1; for (const byte of data) crc = CRC[(crc ^ byte) & 255] ^ (crc >>> 8); return (crc ^ -1) >>> 0; };
function bundle(folder, target) {
  const parts = [], central = [], base = path.dirname(folder);
  let at = 0, count = 0;
  (function look(dir) {
    for (const each of fs.readdirSync(dir, { withFileTypes: true })) {
      const file = path.join(dir, each.name);
      if (each.isDirectory()) { look(file); continue; }
      const data = fs.readFileSync(file), name = Buffer.from(path.relative(base, file).split(path.sep).join('/')), head = Buffer.alloc(30), entry = Buffer.alloc(46);
      head.writeUInt32LE(0x04034B50, 0); head.writeUInt16LE(20, 4); head.writeUInt16LE(0x800, 6); head.writeUInt16LE(0x21, 12);   // (UTF-8 names; 1980)
      head.writeUInt32LE(crcOf(data), 14); head.writeUInt32LE(data.length, 18); head.writeUInt32LE(data.length, 22); head.writeUInt16LE(name.length, 26);
      entry.writeUInt32LE(0x02014B50, 0); entry.writeUInt16LE(20, 4); head.copy(entry, 6, 4, 28); entry.writeUInt32LE(at, 42);
      parts.push(head, name, data); central.push(entry, name);
      at += 30 + name.length + data.length; count++;
    }
  })(folder);
  const list = Buffer.concat(central), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054B50, 0); end.writeUInt16LE(count, 8); end.writeUInt16LE(count, 10); end.writeUInt32LE(list.length, 12); end.writeUInt32LE(at, 16);
  fs.writeFileSync(target, Buffer.concat([...parts, list, end]));
}

// The page's side (page.js), with the packs in `root`
function setup({ electron, host, root, files, android }) {
  const { ipcMain, dialog, shell, app } = electron;
  let busy = false;
  const alone = act => async (_event, ...args) => {
    if (busy) throw stop('A pack is on its way in already.');
    busy = true;
    try { return await act(...args); } finally { busy = false; }
  };
  ipcMain.handle('orre:packs', () => list(root));
  ipcMain.handle('orre:pack-bring', alone(async () => {
    const { filePaths } = await dialog.showOpenDialog({ title: 'Choose a pack, as a zip file', filters: [{ name: 'Pokémon pack', extensions: ['zip'] }] });
    if (!filePaths.length) return null;
    const copied = path.dirname(filePaths[0]) === path.join(files, 'Imported');   // (the picker's copy; on an iPhone maybe the player's own)
    let brought;
    try { brought = await bring(filePaths[0], root, async names => (await dialog.showMessageBox({ title: 'Replace it?', message: `You already have ${names.join(' and ')}.`,
      detail: 'The new one takes its place. Your saves stay as they are.', buttons: ['Cancel', 'Replace'], defaultId: 1, cancelId: 0 })).response === 1); }
    finally { if (copied && (android || brought)) fs.rmSync(filePaths[0], { force: true }); }
    return brought;
  }));
  ipcMain.handle('orre:pack-remove', alone(folder => { remove(root, String(folder)); return list(root); }));
  if (!android) return;
  const { openPath } = shell;
  shell.openPath = async at => {
    const [folder] = path.relative(fs.realpathSync(root), fs.existsSync(at) ? fs.realpathSync(at) : at).split(path.sep);
    if (!folder || folder === '..' || path.isAbsolute(folder)) return openPath(at);
    const target = path.join(app.getPath('downloads'), `${folder}.zip`);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    bundle(path.join(root, folder), target);
    host.say({ files: target });
    return '';
  };
}

module.exports = { plan, list, bring, remove, bundle, setup };
