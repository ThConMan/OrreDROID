// Checks the launcher's side of auto saves (ios/launcher/autosaves.js) on copies of a real memory card that has some:
//   node tools/autosaves_test.js ../orre-launcher CARD_FOLDER EMPTY_FOLDER_TO_WORK_IN [xd]
'use strict';
const fs = require('fs'), path = require('path'), assert = require('assert'), Module = require('module'), crypto = require('crypto');
const [launcher, real, work] = process.argv.slice(2).map(each => path.resolve(each));
const id = process.argv[5] || 'colosseum', all = require('../ios/launcher/autosaves'), autosaves = all.of(id);
all.teach(Module, path.join(launcher, 'src/saves.js'));
const saves = require(path.join(launcher, 'src/saves.js'));
// the card file of each game: its name, size, and where its copies of the save are and what an empty one starts with
const { NAME, SIZE, AT, EMPTY } = { colosseum: { NAME: 'pokemon_colosseum', SIZE: 0x60000, AT: [0x6000, 0x24000, 0x42000], EMPTY: [[0, 0x01010000], [12, 0xFEFF0000]] },
  xd: { NAME: 'PokemonXD', SIZE: 0x56000, AT: [0x6000, 0x2E000], EMPTY: [[0, 0x01010100]] } }[id];
const base = path.join(work, 'colo-port'), root = id === 'xd' ? path.join(base, 'xd') : base, backups = path.join(work, 'backups'), dat = card => path.join(card, `${NAME}.dat`);
const hash = file => crypto.createHash('sha1').update(fs.readFileSync(file)).digest('hex');
const env = { ...process.env, XDG_DATA_HOME: work }, on = [env, 'darwin', id];
const tree = dir => fs.readdirSync(dir, { withFileTypes: true }).flatMap(each => each.isDirectory() ? tree(path.join(dir, each.name)) : [`${path.join(dir, each.name)} ${hash(path.join(dir, each.name))}`]);
function fresh() { fs.rmSync(work, { recursive: true, force: true }); const card = path.join(root, 'card-a'); fs.cpSync(real, card, { recursive: true, preserveTimestamps: true }); return card; }
let passed = 0;
const test = (name, act) => { act(fresh()); passed++; console.log(`ok  ${name}`); };

test('a card with auto saves is backed up, without them', card => {
  const made = saves.backupSaves(card, backups, 'manual');
  assert(made.count >= 2);
  assert(!fs.existsSync(path.join(made.directory, 'files', 'auto')));
  fs.mkdirSync(path.join(card, 'something'));
  assert.throws(() => saves.backupSaves(card, backups, 'manual'), /unexpected folder/);   // (as before for anything else)
});
test('a backup is restored and the auto saves stay', card => {
  const before = tree(path.join(card, 'auto')), made = saves.backupSaves(card, backups, 'manual'), own = hash(dat(card));
  fs.writeFileSync(dat(card), Buffer.alloc(SIZE));
  saves.restoreBackup(made.id, card, backups);
  assert.equal(hash(dat(card)), own);
  assert.deepEqual(tree(path.join(card, 'auto')), before);
});
test('a good save is good, and never written over', card => {
  const before = tree(card);
  assert.equal(autosaves.state(card), 'good');
  assert.equal(autosaves.promote(card), false);
  assert.deepEqual(tree(card), before);
  for (const each of autosaves.list(card)) assert.equal(autosaves.state(path.join(card, 'auto', each.id)), 'good');
});
test('one good copy is enough', card => {
  const file = fs.readFileSync(dat(card));
  for (const at of AT.slice(1)) file[at + 0x9000] ^= 1;
  fs.writeFileSync(dat(card), file);
  assert.equal(autosaves.state(card), 'good');
});
test('a wrong head on any copy: the game refuses the whole card, so it is damaged', card => {
  const was = fs.readFileSync(dat(card));
  AT.forEach((at, i) => {
    const file = Buffer.from(was);
    file[at] = 0;
    fs.writeFileSync(dat(card), file); fs.utimesSync(dat(card), 1e9 + i, 1e9 + i);
    assert.equal(autosaves.state(card), 'damaged');
  });
  assert.equal(autosaves.promote(card), true);
  assert.equal(autosaves.state(card), 'good');
});
test('a save with a wrong byte in each copy is damaged: kept, and the newest auto save takes its place', card => {
  const file = fs.readFileSync(dat(card));
  AT.forEach((at, i) => { file[at + 0x500 + i] ^= 1; });
  fs.writeFileSync(dat(card), file);
  const bad = hash(dat(card)), newest = autosaves.list(card)[0];
  assert.equal(autosaves.state(card), 'damaged');
  assert.equal(autosaves.promote(card), true);
  const [kept] = fs.readdirSync(path.join(card, 'damaged'));
  assert.equal(hash(dat(path.join(card, 'damaged', kept))), bad);
  assert.equal(hash(dat(card)), hash(dat(path.join(card, 'auto', newest.id))));
  assert.equal(autosaves.promote(card), false);
});
test('no save, or the empty file the game makes before a first one: the newest auto save is it', card => {
  fs.rmSync(dat(card));
  assert.equal(autosaves.state(card), 'none');
  assert.equal(autosaves.promote(card), true);
  const file = Buffer.alloc(SIZE);
  for (const at of AT) for (const [k, word] of EMPTY) file.writeUInt32BE(word, at + k);
  fs.writeFileSync(dat(card), file);
  assert.equal(autosaves.state(card), 'none');
  assert.equal(autosaves.promote(card), true);
  assert.equal(autosaves.state(card), 'good');
  assert(!fs.existsSync(path.join(card, 'damaged')));
});
test('kept: a save of its own in a free place, everything else as it was', card => {
  fs.writeFileSync(path.join(card, 'pokemon-packs.json'), '{"rows":[1]}');
  const before = tree(card), [each] = autosaves.list(card), free = saves.freeSlot(...on), target = saves.slotDirectory(...on, free);
  assert.equal(free, 2);
  autosaves.keep(card, each.id, target);
  assert.deepEqual(tree(card), before);
  assert.equal(hash(dat(target)), hash(dat(path.join(card, 'auto', each.id))));
  assert(fs.existsSync(path.join(target, 'pokemon-packs.json')) && !fs.existsSync(path.join(target, 'auto')));
  assert.deepEqual(saves.listSlots(...on).map(item => [item.slot, item.active, Boolean(item.save)]), [[1, true, true], [2, false, true]]);
  assert.throws(() => autosaves.keep(card, each.id, target), /already/);
  assert.throws(() => autosaves.keep(card, '../../x', path.join(root, 'card-a-3')), /no longer/);
  assert.throws(() => autosaves.keep(card, '99999999', path.join(root, 'card-a-3')), /no longer/);
  assert(!fs.existsSync(path.join(root, 'card-a-3')));
});
test('deleted: that one only', card => {
  const own = hash(dat(card)), were = autosaves.list(card);
  autosaves.remove(card, were[0].id);
  assert.deepEqual(autosaves.list(card), were.slice(1));
  assert.equal(hash(dat(card)), own);
});
test('a deleted save does not come back from its auto saves, and they are put away with the backups', card => {
  const [each] = autosaves.list(card), autos = autosaves.list(card).length;
  autosaves.putAway(card, backups);
  saves.deleteSlot(1, ...on, backups);
  assert.equal(autosaves.promote(card), false);
  assert(!fs.existsSync(dat(card)));
  const [away] = fs.readdirSync(path.join(backups, 'Auto saves of deleted saves'));
  assert.equal(fs.readdirSync(path.join(backups, 'Auto saves of deleted saves', away, 'auto')).length, autos);
  assert.equal(saves.listBackups(backups).length, 1);
  assert(each.id);
});
test('put away, then put back when the deleting fails', card => {
  const before = tree(card);
  autosaves.putAway(card, backups)();
  assert.deepEqual(tree(card), before);
});
const spoil = card => { const file = fs.readFileSync(dat(card)); AT.forEach((at, i) => { file[at + 0x500 + i] ^= 1; }); fs.writeFileSync(dat(card), file); };
const NAMES = ['dat', 'stat', 'boxes', 'boxes2', 'shadows'].map(part => `${NAME}.${part}`);
test('the disk fills up at each step of a promotion, and it is tried again: the damaged save and its boxes are kept as they were', card => {
  for (const name of NAMES) if (!fs.existsSync(path.join(card, name))) fs.writeFileSync(path.join(card, name), name);
  fs.writeFileSync(path.join(card, NAMES[2]), 'my own boxes'); spoil(card);
  const was = NAMES.map(name => hash(path.join(card, name))), start = path.join(work, 'start'), copy = fs.copyFileSync;
  fs.cpSync(card, start, { recursive: true, preserveTimestamps: true });
  let stopped = 0;
  for (let at = 1; at < 20; at++) {
    fs.rmSync(card, { recursive: true }); fs.cpSync(start, card, { recursive: true, preserveTimestamps: true });
    let n = 0;
    fs.copyFileSync = (...args) => { if (++n === at) throw Object.assign(new Error('full'), { code: 'ENOSPC' }); return copy(...args); };
    let failed = false;
    try { autosaves.promote(card); } catch (error) { assert.equal(error.code, 'ENOSPC'); failed = true; } finally { fs.copyFileSync = copy; }
    if (!failed) break;
    stopped++;
    assert.equal(hash(dat(card)), was[0]);
    assert.equal(autosaves.promote(card), true);
    const kept = fs.readdirSync(path.join(card, 'damaged'));
    assert.equal(kept.length, 1);
    assert.deepEqual(NAMES.map(name => hash(path.join(card, 'damaged', kept[0], name))), was);
    assert.equal(autosaves.state(card), 'good');
  }
  assert(stopped >= 7);
});
test('a damaged save is in the list of backups, once, before anything takes its place, and can be restored', card => {
  spoil(card);
  const bad = hash(dat(card)), tell = each => autosaves.backUpDamaged(each, saves, backups);
  assert.throws(() => autosaves.promote(card, () => { throw new Error('no backup'); }), /no backup/);
  assert.equal(hash(dat(card)), bad);
  assert.equal(autosaves.promote(card, tell), true);
  tell(card);
  const [made, more] = saves.listBackups(backups);
  assert(!more); assert.equal(made.source, card);
  saves.restoreBackup(made.id, card, backups);
  assert.equal(hash(dat(card)), bad);
});
test('a save with only auto saves, not the one in use, is found', card => {
  const other = path.join(root, 'card-a-7');
  fs.mkdirSync(other); fs.cpSync(path.join(card, 'auto'), path.join(other, 'auto'), { recursive: true });
  for (const name of ['xd', 'card-a-1', 'card-a-x', 'card-a-70x']) fs.mkdirSync(path.join(root, name));
  assert.deepEqual(saves.listSlots(...on).map(each => each.slot), [1]);
  assert.deepEqual(autosaves.cards(root).map(each => each.slot), [1, 7]);
  assert.equal(autosaves.promote(other), true);
  assert.deepEqual(saves.listSlots(...on).map(each => each.slot), [1, 7]);
});
test('the traded Shadow Pokemon past the save\'s tables go with an auto save and with a backup', card => {
  const [each] = autosaves.list(card), name = `${NAME}.shadows`;
  fs.writeFileSync(path.join(card, name), 'the save\'s'); fs.writeFileSync(path.join(card, 'auto', each.id, name), 'the auto save\'s');
  const made = saves.backupSaves(card, backups, 'manual'), target = path.join(root, 'card-a-2');
  fs.rmSync(path.join(card, name));
  saves.restoreBackup(made.id, card, backups);
  assert.equal(fs.readFileSync(path.join(card, name), 'utf8'), 'the save\'s');
  autosaves.keep(card, each.id, target);
  assert.equal(fs.readFileSync(path.join(target, name), 'utf8'), 'the auto save\'s');
});
test('the other game has none of it', card => {
  const other = all.of(id === 'xd' ? 'colosseum' : 'xd');
  assert.deepEqual(other.list(card), []); assert.equal(other.state(card), 'none'); assert.equal(other.promote(card), false);
});
fs.rmSync(work, { recursive: true, force: true });
console.log(`all ${passed} passed`);
