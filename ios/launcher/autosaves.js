'use strict';
// The games' auto saves (host/autosave.c), for the launcher's Saves page. Each memory card folder, one for each save, has a
// folder auto with a folder for each auto save, 00000001 and up: the card file, what is beside it and info.txt.
// It is the same for both games: of(game) gives these functions for one, and only its save file (GAMES) is its own.
// Nothing here writes over a save of the player's own, but for one the game cannot load, and that is kept first.
const fs = require('node:fs'), path = require('node:path'), crypto = require('node:crypto');

const PARTS = ['boxes', 'boxes2', 'shadows', 'stat', 'dat'];   // the .dat last: with it, it is a save
const HEAD = 0x6000, HASHED = 0x1DFD8, HASH_AT = 0x1DFEC;
const sha1 = bytes => crypto.createHash('sha1').update(bytes).digest();

// The launcher's own saves.js takes any folder on a memory card for a mistake and makes no backup then, and its backups leave
// out the traded Shadow Pokemon past the save's own tables (.shadows)
const OURS = ['auto', 'damaged'];
function teach(Module, savesFile) {
  xdSave = path.join(path.dirname(path.resolve(savesFile)), 'xd-save.js');
  if (Module._cache[path.resolve(savesFile)]) throw new Error('saves.js was loaded before autosaves.js could teach it');
  const read = Module._extensions['.js'], from = "return ['.stfolder',", files = '(dat|stat|boxes2?)$';
  Module._extensions['.js'] = (module, file) => {
    if (path.resolve(file) !== path.resolve(savesFile)) return read(module, file);
    const text = fs.readFileSync(file, 'utf8');
    if (text.split(from).length !== 2 || text.split(files).length !== 2) throw new Error("the launcher's saves.js has changed: see autosaves.js");
    module._compile(text.replace(from, `return [${OURS.map(name => `'${name}'`).join(', ')}, '.stfolder',`).replace(files, () => '(dat|stat|boxes2?|shadows)$'), file);
  };
}

// --- a card file's copies of the save, as each game looks at them (host/autosavegame.c, host/xd/autosavegame.c: copy_whole, copy_blank)
// With one head a game doesn't take, it refuses the whole card
function headColosseum(copy) {
  let sum = 0;
  for (let i = 0; i < 8; i++) sum = (sum + copy.readUInt32BE(i * 4)) >>> 0;
  return !sum && copy[0] === 1 && copy[1] === 1;
}
function wholeColosseum(copy) {
  let key = Buffer.from(copy.subarray(HASH_AT, HASH_AT + 20)).map(byte => ~byte & 255);
  for (let i = 0x18; i < HASHED; i += 20) {
    const next = sha1(copy.subarray(i, i + 20));
    for (let k = 0; k < 20; k++) copy[i + k] ^= key[k];
    key = next;
  }
  copy.fill(0, 0x0C, 0x10);
  return sha1(copy.subarray(0, HASHED)).equals(copy.subarray(HASH_AT, HASH_AT + 20));
}
let xdSave;   // (the launcher's own reader of XD's save: teach() says where)
const headXd = copy => copy[0] === 1 && copy[1] === 1 && copy[2] === 1;
const wholeXd = copy => require(xdSave).decipher(copy.subarray(8)).valid;
const GAMES = {
  colosseum: { NAME: 'pokemon_colosseum', COPY: 0x1E000, COPIES: 3, head: headColosseum, whole: wholeColosseum, blank: [[0, 0x01010000], [12, 0xFEFF0000]] },
  xd: { NAME: 'PokemonXD', COPY: 0x28000, COPIES: 2, head: headXd, whole: wholeXd, blank: [[0, 0x01010100]] }
};

function forGame({ NAME, COPY, COPIES, head, whole, blank: words }) {
  const SIZE = HEAD + COPIES * COPY, EACH = Array.from({ length: COPIES }, (_, i) => HEAD + i * COPY);
  function blank(file) {
    if (file.length !== SIZE) return false;
    const copy = Buffer.alloc(COPY);
    for (const [at, word] of words) copy.writeUInt32BE(word, at);
    return EACH.every(at => file.subarray(at, at + COPY).equals(copy));
  }
  // 'none' no game was ever saved there, 'good' one that loads, 'damaged' one that doesn't, 'unknown' it can't be read now
  const looked = new Map();
  function state(card) {
    const at = path.join(card, `${NAME}.dat`);
    let stat, file;
    try { stat = fs.statSync(at); } catch (error) { return error.code === 'ENOENT' ? 'none' : 'unknown'; }
    const key = `${stat.size} ${stat.mtimeMs}`, before = looked.get(at);
    if (before?.key === key) return before.is;
    try { file = fs.readFileSync(at); } catch (_) { return 'unknown'; }
    const copies = file.length === SIZE ? EACH.map(from => Buffer.from(file.subarray(from, from + COPY))) : [];
    const is = blank(file) ? 'none' : copies.length && copies.every(head) && copies.some(copy => copy.readInt32BE(4) > 0 && whole(copy)) ? 'good' : 'damaged';
    looked.set(at, { key, is });
    return is;
  }

  // --- files
  function put(from, to) {
    const making = `${to}.new`;
    try {
      fs.copyFileSync(from, making);
      const open = fs.openSync(making, 'r+');
      try { fs.fsyncSync(open); } finally { fs.closeSync(open); }
      fs.renameSync(making, to);
    } catch (error) { fs.rmSync(making, { force: true }); throw error; }
  }
  function putAll(from, to) {
    for (const part of PARTS) {
      const file = path.join(from, `${NAME}.${part}`);
      if (part === 'dat' || part === 'stat' || fs.existsSync(file)) put(file, path.join(to, `${NAME}.${part}`));
    }
  }
  const folder = (card, id) => {
    if (!/^\d{8}$/.test(String(id))) throw new Error('That auto save is no longer there.');
    return path.join(card, 'auto', id);
  };

  // The auto saves of one memory card, newest first
  function list(card) {
    let names = [];
    try { names = fs.readdirSync(path.join(card, 'auto')); } catch (_) { /* none yet */ }
    const found = [];
    for (const id of names.filter(name => /^\d{8}$/.test(name)).sort().reverse()) {
      try {
        const stat = fs.statSync(path.join(card, 'auto', id, `${NAME}.dat`)), info = {};
        if (stat.size !== SIZE) continue;
        try { for (const line of fs.readFileSync(path.join(card, 'auto', id, 'info.txt'), 'utf8').split('\n')) { const at = line.indexOf('='); if (at > 0) info[line.slice(0, at)] = line.slice(at + 1).trim(); } } catch (_) { /* (its time is enough) */ }
        found.push({ id, trainer: info.trainer || '', place: info.place || '', played: Number(info.played) || 0, savedAt: Number(info.saved) * 1000 || stat.mtimeMs });
      } catch (_) { /* not a whole one */ }
    }
    return found;
  }

  // The damaged save of a card, kept in damaged/. The folder is put together beside its place and named last: one that is
  // there is whole, and never written to again. A promotion that stops half way leaves the auto save's boxes beside the
  // damaged save, and the next try must not keep those over the player's.
  function setAside(card) {
    const dat = path.join(card, `${NAME}.dat`), made = String(Math.floor(fs.statSync(dat).mtimeMs / 1000)), making = path.join(card, 'damaged', 'new');
    let place = path.join(card, 'damaged', made);
    for (let k = 2; fs.existsSync(place); k++) {
      const there = path.join(place, `${NAME}.dat`);
      if (fs.existsSync(there) && fs.readFileSync(there).equals(fs.readFileSync(dat))) return;
      place = path.join(card, 'damaged', `${made}-${k}`);
    }
    fs.rmSync(making, { recursive: true, force: true });
    fs.mkdirSync(making, { recursive: true });
    try {
      for (const part of PARTS) if (fs.existsSync(path.join(card, `${NAME}.${part}`))) put(path.join(card, `${NAME}.${part}`), path.join(making, `${NAME}.${part}`));
      fs.renameSync(making, place);
    } catch (error) { fs.rmSync(making, { recursive: true, force: true }); throw error; }
  }

  // The damaged saves kept there, by the game as well, as backups of the card: so Restore a backup lists them
  const IN_BACKUPS = 'in-backups.txt';
  function backUpDamaged(card, saves, backups) {
    let names = [];
    try { names = fs.readdirSync(path.join(card, 'damaged')).filter(name => /^\d+(-\d+)?$/.test(name)); } catch (_) { /* none */ }
    for (const name of names) {
      const from = path.join(card, 'damaged', name), mark = path.join(from, IN_BACKUPS);
      if (fs.existsSync(mark) || !fs.existsSync(path.join(from, `${NAME}.dat`))) continue;
      const made = saves.backupSaves(from, backups, 'damaged'), manifest = path.join(made.directory, 'manifest.json');
      const about = JSON.parse(fs.readFileSync(manifest, 'utf8'));
      fs.writeFileSync(`${manifest}.new`, JSON.stringify({ ...about, source: card }, null, 2));
      fs.renameSync(`${manifest}.new`, manifest);
      fs.writeFileSync(mark, `${made.id}\n`);
    }
    return names.length;
  }

  // Every card folder there is, whether or not a save of the player's is on it
  function cards(root) {
    let names = [];
    try { names = fs.readdirSync(root, { withFileTypes: true }).filter(each => each.isDirectory()).map(each => each.name); } catch (_) { /* none yet */ }
    return names.flatMap(name => {
      const found = /^card-a(?:-([1-9]\d?))?$/.exec(name), slot = found && Number(found[1] || 1);
      return slot && (slot > 1 || !found[1]) ? [{ slot, directory: path.join(root, name) }] : [];
    }).sort((a, b) => a.slot - b.slot);
  }

  // A card with auto saves and no save of the player's that loads: the newest is its save from now on, as the game itself
  // does when it starts (colo_autosave_promote). A damaged one is kept in damaged/ first, and kept(card) is told.
  function promote(card, kept = () => {}) {
    const newest = list(card)[0];
    if (!newest) return false;
    const is = state(card);
    if (is !== 'none' && is !== 'damaged') return false;
    if (is === 'damaged') { setAside(card); kept(card); }
    putAll(folder(card, newest.id), card);
    return true;
  }

  // An auto save as a save of its own, on a card nothing is on yet
  function keep(card, id, target) {
    const from = folder(card, id);
    if (!fs.existsSync(path.join(from, `${NAME}.dat`))) throw new Error('That auto save is no longer there.');
    if (fs.existsSync(target)) throw new Error('There is something in that place already.');
    fs.mkdirSync(target, { recursive: true });
    try {
      const rows = path.join(card, 'pokemon-packs.json');   // which Pokemon of the packs is which, in this card's saves
      if (fs.existsSync(rows)) put(rows, path.join(target, 'pokemon-packs.json'));
      putAll(from, target);
    } catch (error) { fs.rmSync(target, { recursive: true, force: true }); throw error; }
  }

  function remove(card, id) {
    const from = folder(card, id), old = path.join(card, 'auto', 'old');
    fs.rmSync(old, { recursive: true, force: true });
    if (fs.existsSync(from)) fs.renameSync(from, old);
    fs.rmSync(old, { recursive: true, force: true });
  }

  // The folders a deleted save leaves behind go to its backups: left there, the game would bring the save back from them
  function putAway(card, backups) {
    const moved = [];
    const target = path.join(backups, 'Auto saves of deleted saves', `${path.basename(card)} ${new Date().toISOString().replace(/[:.]/g, '-')}`);
    const back = () => { for (const [from, to] of moved.reverse()) fs.renameSync(to, from); };
    try {
      for (const name of OURS) {
        const from = path.join(card, name), to = path.join(target, name);
        if (!fs.existsSync(from)) continue;
        fs.mkdirSync(target, { recursive: true });
        fs.renameSync(from, to);
        moved.push([from, to]);
      }
    } catch (error) { back(); throw error; }
    return back;
  }

  return { state, list, cards, backUpDamaged, promote, keep, remove, putAway };
}

const made = new Map(Object.entries(GAMES).map(([id, game]) => [id, forGame(game)]));
const of = id => { if (!made.has(id)) throw new Error(`No auto saves are known for ${id}.`); return made.get(id); };

module.exports = { teach, of };
