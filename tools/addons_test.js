// Checks texture packs and translations brought from a zip (ios/launcher/addons.js), with the launcher's own readers if given it:
//   node tools/addons_test.js EMPTY_FOLDER_TO_WORK_IN [LAUNCHER_SRC]
'use strict';
const fs = require('fs'), path = require('path'), assert = require('assert'), zlib = require('zlib');
const addons = require('../ios/launcher/addons'), work = path.resolve(process.argv[2]), src = process.argv[3] && path.resolve(process.argv[3]);
const at = name => path.join(work, name);
function zipOf(files) {
  const local = [], central = []; let from = 0;
  for (const [name, text] of Object.entries(files)) {
    const data = Buffer.from(text), packed = zlib.deflateRawSync(data), n = Buffer.from(name), head = Buffer.alloc(30), entry = Buffer.alloc(46);
    head.writeUInt32LE(0x04034B50, 0); head.writeUInt16LE(8, 8); head.writeUInt32LE(packed.length, 18); head.writeUInt32LE(data.length, 22); head.writeUInt16LE(n.length, 26);
    entry.writeUInt32LE(0x02014B50, 0); entry.writeUInt16LE(8, 10); entry.writeUInt32LE(packed.length, 20); entry.writeUInt32LE(data.length, 24); entry.writeUInt16LE(n.length, 28); entry.writeUInt32LE(from, 42);
    local.push(head, n, packed); central.push(entry, n); from += 30 + n.length + packed.length;
  }
  const list = Buffer.concat(central), end = Buffer.alloc(22), count = Object.keys(files).length;
  end.writeUInt32LE(0x06054B50, 0); end.writeUInt16LE(count, 8); end.writeUInt16LE(count, 10); end.writeUInt32LE(list.length, 12); end.writeUInt32LE(from, 16);
  return Buffer.concat([...local, list, end]);
}
const tree = (dir, under = '') => fs.existsSync(dir) ? fs.readdirSync(dir, { withFileTypes: true }).flatMap(each => each.isDirectory() ? tree(path.join(dir, each.name), `${under}${each.name}/`) : [under + each.name]).sort() : [];
const game = folder => JSON.parse(fs.readFileSync(path.join(folder, 'pack.json'))).game === 'GXXE01' ? at('xd') : at('languages');
const rootOf = { textures: () => at('textures'), languages: game };
let passed = 0;
async function test(name, kind, files, want, { zip = 'My Pack!.zip', answer = true, keep } = {}) {
  if (!keep) fs.rmSync(work, { recursive: true, force: true });
  fs.mkdirSync(work, { recursive: true });
  fs.writeFileSync(at(zip), Buffer.isBuffer(files) ? files : zipOf(files));
  const doing = addons.bring(kind, at(zip), rootOf[kind], () => answer);
  if (want instanceof RegExp) await assert.rejects(doing, want);
  else { await doing; assert.deepEqual(tree(work).filter(each => !each.endsWith('.zip')), want.slice().sort()); }
  assert(!fs.existsSync(at(`.orre-${kind}`)), 'left its work behind');
  console.log(`ok  ${name}`); passed++;
}
(async () => {
  const T = 'tex1_64x64_ab_14.png', pack = JSON.stringify({ name: 'Polski', language: 'pl', game: 'GC6E01' }), xd = JSON.stringify({ name: 'Polski', game: 'GXXE01' });
  await test('textures, loose', 'textures', { [T]: 'a', 'readme.txt': 'x' }, [`textures/My Pack/${T}`]);
  if (src) assert(require(path.join(src, 'port.js')).customTexturesPresent(at('textures')), "the launcher doesn't see them");
  await test('textures, in folders', 'textures', { [`GC6E01/menus/${T}`]: 'a', [`GC6E01/b/${T}`]: 'b' }, [`textures/My Pack/GC6E01/b/${T}`, `textures/My Pack/GC6E01/menus/${T}`]);
  await test('again: the new one in its place', 'textures', { [T]: 'c' }, [`textures/My Pack/${T}`], { keep: true });
  await test('again, answered no', 'textures', { [`x/${T}`]: 'd' }, [`textures/My Pack/${T}`], { keep: true, answer: false });
  await test('no way out of the folder', 'textures', { [`../../${T}`]: 'a', [`__MACOSX/${T}`]: 'b' }, /no textures/);
  await test('nothing in it', 'textures', { 'readme.txt': 'x' }, /no textures/);
  await test('not a zip', 'textures', Buffer.from('nothing'.repeat(30)), /damaged/);
  await test('a translation in its folder', 'languages', { 'pl/pack.json': pack, 'pl/text.txt': 't', 'pl/font.png': 'f' }, ['languages/pl/font.png', 'languages/pl/pack.json', 'languages/pl/text.txt']);
  if (src) assert.equal(require(path.join(src, 'language-packs.js')).localPacks(at('languages')).length, 1, "the launcher doesn't list it");
  await test("a translation without one: the zip's name", 'languages', { 'pack.json': pack, 'text.txt': 't' }, ['languages/My-Pack/pack.json', 'languages/My-Pack/text.txt']);
  await test("XD's goes with XD's", 'languages', { 'pl/pack.json': xd, 'pl/text.txt': 't' }, ['xd/pl/pack.json', 'xd/pl/text.txt']);
  await test('not a translation', 'languages', { 'pack.json': pack }, /no translation/);
  await test('a pack.json that is no JSON', 'languages', { 'pl/pack.json': '{', 'pl/text.txt': 't' }, /JSON/);
  fs.rmSync(work, { recursive: true, force: true });
  console.log(`${passed} passed`);
})().catch(error => { console.error(error); process.exit(1); });
