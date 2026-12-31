// Checks Pokemon packs brought from a zip (ios/launcher/packs.js), with the launcher's own reader if given a disc:
//   node tools/packs_test.js EMPTY_FOLDER_TO_WORK_IN [LAUNCHER_SRC DISC]
'use strict';
const fs = require('fs'), path = require('path'), assert = require('assert'), zlib = require('zlib');
const packs = require('../ios/launcher/packs'), work = path.resolve(process.argv[2]), root = path.join(work, 'Pokemon Packs');
const [src, disc] = process.argv.slice(3);
const theirs = src && require(path.resolve(src, 'pokemon-packs.js')), tables = disc && theirs.readGameTables(disc);
const mon = name => JSON.stringify(tables ? { ...theirs.exportSpec(tables, 280), name } : { name });
function zipOf(files, { cut = 0, size } = {}) {
  const local = [], central = []; let at = 0;
  for (const [name, text] of Object.entries(files)) {
    const data = Buffer.from(text), packed = zlib.deflateRawSync(data), n = Buffer.from(name), head = Buffer.alloc(30), entry = Buffer.alloc(46);
    head.writeUInt32LE(0x04034B50, 0); head.writeUInt16LE(8, 8); head.writeUInt32LE(packed.length, 18); head.writeUInt32LE(data.length, 22); head.writeUInt16LE(n.length, 26);
    entry.writeUInt32LE(0x02014B50, 0); entry.writeUInt16LE(8, 10); entry.writeUInt32LE(packed.length, 20); entry.writeUInt32LE(size || data.length, 24); entry.writeUInt16LE(n.length, 28); entry.writeUInt32LE(at, 42);
    if (cut) packed.fill(0xFF, 0, cut);
    local.push(head, n, packed); central.push(entry, n); at += 30 + n.length + packed.length;
  }
  const list = Buffer.concat(central), end = Buffer.alloc(22), count = Object.keys(files).length;
  end.writeUInt32LE(0x06054B50, 0); end.writeUInt16LE(count, 8); end.writeUInt16LE(count, 10); end.writeUInt32LE(list.length, 12); end.writeUInt32LE(at, 16);
  return Buffer.concat([...local, list, end]);
}
const tree = (dir, under = '') => fs.existsSync(dir) ? fs.readdirSync(dir, { withFileTypes: true }).flatMap(each => each.isDirectory() ? tree(path.join(dir, each.name), `${under}${each.name}/`) : [under + each.name]).sort() : [];
let passed = 0, asked;
async function test(name, files, want, { zip = 'My Pack!.zip', options, keep, answer = true } = {}) {
  if (!keep) fs.rmSync(work, { recursive: true, force: true });
  fs.mkdirSync(work, { recursive: true });
  const file = path.join(work, zip);
  fs.writeFileSync(file, Buffer.isBuffer(files) ? files : zipOf(files, options));
  asked = null;
  const doing = packs.bring(file, root, names => { asked = names; return answer; });
  if (want instanceof RegExp) await assert.rejects(doing, want); else { await doing; assert.deepEqual(tree(root), want.slice().sort()); }
  assert(!fs.existsSync(path.join(work, '.orre-pack')), 'left its work behind');
  if (tables && !(want instanceof RegExp)) {
    const read = theirs.loadPacks(root, tables, { ids: {} });
    assert.deepEqual(read.problems, []); assert.equal(read.pokemon.length, want.filter(each => each.endsWith('pokemon.json')).length);
  }
  passed++; console.log(`ok  ${name}`);
}
(async () => {
  const M = mon('MOONFANG'), E = mon('ECLIPSE');
  await test('a pack folder', { 'moon-pack/pack.json': '{"name":"Moon Pack"}', 'moon-pack/moonfang/pokemon.json': M, 'moon-pack/eclipse/pokemon.json': E }, ['moon-pack/pack.json', 'moon-pack/moonfang/pokemon.json', 'moon-pack/eclipse/pokemon.json']);
  assert.deepEqual(packs.list(root), [{ folder: 'moon-pack', name: 'Moon Pack', pokemon: ['ECLIPSE', 'MOONFANG'] }]);
  await test('brought again: asked, and kept on No', { 'moon-pack/moonfang/pokemon.json': M }, ['moon-pack/pack.json', 'moon-pack/moonfang/pokemon.json', 'moon-pack/eclipse/pokemon.json'], { keep: true, answer: false });
  assert.deepEqual(asked, ['moon-pack']);
  await test('a damaged one leaves the old pack', { 'moon-pack/moonfang/pokemon.json': M }, /damaged/, { keep: true, options: { cut: 6 } });
  assert.equal(tree(root).length, 3);
  await test('brought again: replaced whole on Yes', { 'Moon-Pack/moonfang/pokemon.json': M }, ['Moon-Pack/moonfang/pokemon.json'], { keep: true });
  packs.remove(root, 'Moon-Pack'); assert.deepEqual(tree(root), []);
  assert.throws(() => packs.remove(root, '../x'), /isn't there/);
  await test("the pack's inside", { 'pack.json': '{}', 'moonfang/pokemon.json': M }, ['My-Pack/pack.json', 'My-Pack/moonfang/pokemon.json']);
  await test('one Pokemon alone', { 'pokemon.json': M }, ['My-Pack/My-Pack/pokemon.json']);
  await test('all of mods/pokemon, two packs, Mac extras', { 'mods/pokemon/a/x/pokemon.json': M, 'mods/pokemon/b/x/pokemon.json': E, '__MACOSX/mods/pokemon/a/x/pokemon.json': 'x', 'mods/pokemon/a/.DS_Store': 'x' }, ['a/x/pokemon.json', 'b/x/pokemon.json']);
  await test('names the launcher would not take, Windows slashes', { 'Pok\u00e9 Pack (v2)\\Moon Fang\\Pokemon.json': M }, ['Poke-Pack-v2/Moon-Fang/pokemon.json']);
  await test('names that come to the same', { 'p/a b/pokemon.json': M, 'p/a-b/pokemon.json': E }, ['p/a-b/pokemon.json', 'p/a-b-2/pokemon.json']);
  await test('originals come too, programs do not', { 'p/m/pokemon.json': M, 'p/m/originals/README.txt': 'hi', 'p/m/run.exe': 'x' }, ['p/m/pokemon.json', 'p/m/originals/readme.txt']);
  await test('a way out of the folder is not taken', { '../../x/pokemon.json': M }, /no Pokémon/);
  await test('no Pokemon', { 'readme.txt': 'x' }, /no Pokémon/);
  await test('not a zip', Buffer.from('hello there, not a zip at all'), /damaged/);
  await test('a file too big', { 'p/m/pokemon.json': M }, /too big/, { options: { size: 9 << 20 } });
  await test('one made here, out as a zip and back', { 'p/m/pokemon.json': M, 'p/m/originals/a.txt': 'hi', 'p/pack.json': '{}' }, ['p/m/pokemon.json', 'p/m/originals/a.txt', 'p/pack.json']);
  packs.bundle(path.join(root, 'p'), path.join(work, 'p.zip'));
  await test('...and back', fs.readFileSync(path.join(work, 'p.zip')), ['p/m/pokemon.json', 'p/m/originals/a.txt', 'p/pack.json']);
  if (process.env.KEEP_ZIP) fs.copyFileSync(path.join(work, 'My Pack!.zip'), process.env.KEEP_ZIP);
  fs.rmSync(work, { recursive: true, force: true });
  console.log(`${passed} passed${tables ? ", read by the launcher's own reader" : ''}`);
})().catch(error => { console.error(error); process.exit(1); });
