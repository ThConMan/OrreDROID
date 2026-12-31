'use strict';
// The launcher's first look at its games works out the name of every Pokémon, move and item, in case one of the Story
// party's Pokémon must stay home from an online room and the page has to say why. For that it reads the whole Pokédex off
// the disc, pictures and all: most of the wait on a phone before its first page. These names are looked up only when a
// message has one in it. The messages are the same. An ordinary save can need one (an Eevee that a room for both games won't
// take), so those looked up once are kept in a file, for the next start.
const fs = require('node:fs'), path = require('node:path');
const CHANGES = {
  'main.js': ['\nfunction partyNames() {\n', `
const quick = require(${JSON.stringify(__filename)});
function partyNames() {
  let all = null;
  const from = kind => id => quick.remember(teamDisc, kind, id, () => (all = all || allPartyNames())[kind]?.(id));
  return { species: from('species'), move: from('move'), item: from('item') };
}
function allPartyNames() {
`],
  'crossplay.js': ['const name = names.species?.(species) || `Pokémon #${species}`;', 'const name = { toString: () => names.species?.(species) || `Pokémon #${species}` };']
};
const text = file => fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
// A launcher with other words in these files is left as it is: it is only slower to start then
const known = src => Object.entries(CHANGES).every(([name, [from]]) => text(path.join(src, name)).split(from).length === 2);

// The names of the disc's own Pokémon, moves and items, which are always the same. The numbers between and past them are
// Pokémon packs' and the later generations', and can be another's the next time: those are always looked up.
const OWN = { species: id => (id > 0 && id <= 251) || (id >= 277 && id <= 411), move: id => id > 0 && id <= 354, item: id => id > 0 && id <= 376 };
let file = null, kept = null;
function remember(discOf, kind, id, look) {
  let key = null;
  if (file && OWN[kind](id)) try {
    const disc = discOf(), stat = fs.statSync(disc);
    key = `${path.basename(disc)} ${stat.size} ${Math.round(stat.mtimeMs)} ${kind} ${id}`;
    if (!kept) { try { kept = new Map(Object.entries(JSON.parse(fs.readFileSync(file, 'utf8')))); } catch (_) { kept = new Map(); } }
    if (typeof kept.get(key) === 'string') return kept.get(key);
  } catch (_) { key = null; }   // (no disc: as the launcher has it)
  const name = look();
  if (key && typeof name === 'string') try {
    kept.set(key, name);
    fs.writeFileSync(`${file}.new`, JSON.stringify(Object.fromEntries(kept)));
    fs.renameSync(`${file}.new`, file);
  } catch (_) { /* no room: looked up again next time */ }
  return name;
}

function teach(Module, src, names = null) {
  file = names; kept = null;
  const folder = path.resolve(src);
  if (!known(folder)) return;
  const read = Module._extensions['.js'];
  Module._extensions['.js'] = (module, file) => {
    const change = path.dirname(path.resolve(file)) === folder && CHANGES[path.basename(file)];
    if (!change) return read(module, file);
    module._compile(text(file).replace(change[0], () => change[1]), file);
  };
}
module.exports = { teach, known, remember, CHANGES };
