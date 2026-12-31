'use strict';
// quick_test.js LAUNCHER_SRC : quick.js's crossplay.js says what the launcher's own does, and asks for no name without need
const path = require('node:path'), fs = require('node:fs'), Module = require('node:module'), quick = require('../ios/launcher/quick.js');
const src = path.resolve(process.argv[2]), file = path.join(src, 'crossplay.js');
if (!quick.known(src)) { console.log('FAIL: the launcher has other words in main.js or crossplay.js'); process.exit(1); }
const own = require(file); delete require.cache[file];
quick.teach(Module, src);
const ours = require(file);
let asked = 0, bad = 0, said = 0;
const names = { species: id => (asked++, id % 7 ? `Species ${id}` : undefined), move: id => `Move ${id}`, item: id => `Item ${id}` };
const good = [0, 0, 0, 4, 0, 0, 70, 1, 0, 2, 0, 3, 0, 4, 0, ...Array(6).fill(10), ...Array(6).fill(0), '-'];
const wires = [good, null];
for (const [at, values] of Object.entries({ 3: [0, 99], 4: [1, 2, 3], 5: [500, 0x2a6, 13], 6: [300], 7: [355, 2, 9999, 400], 8: [9], 15: [99], 21: [300], 27: ['0600', '0041'] }))
  for (const value of values) { const wire = [...good]; wire[at] = value; wires.push(wire); }
for (const options of [{}, { later: true }, { gen6: true, fairy: true, gen6Items: true }, { gen7: true, gen7Items: true, hiddenAbilities: true, hiddenAbility: () => true, secondAbility: () => true }])
  for (const species of [1, 7, 252, 300, 411, 450, 700, 900, 5000]) for (const wire of wires) for (const shadow of [false, true]) {
    const a = own.memberProblems(species, wire, names, shadow, options); asked = 0;
    const b = ours.memberProblems(species, wire, names, shadow, options);
    said += b.length;
    if (JSON.stringify(a) !== JSON.stringify(b) || (!b.length && asked)) { bad++; console.log('FAIL', species, wire, options, a, b, asked); }
  }
// main.js's names: nothing is read until one is asked for, once only, and a disc that can't be read gives none
const change = quick.CHANGES['main.js'][1];
let reads = 0;
const make = body => new Function('count', 'require', 'teamDisc', `${change}count(); ${body} }; return partyNames;`.replace(/\n};/, '\n}'))(() => reads++, require, () => __filename);
const found = make("return { species: id => 'S' + id, move: id => 'M' + id, item: id => 'I' + id };")();
if (reads || found.species(3) !== 'S3' || found.move(4) !== 'M4' || found.item(5) !== 'I5' || reads !== 1) { bad++; console.log('FAIL names', reads); }
const none = make('return {};')();
if (none.species(1) !== undefined || none.item(1) !== undefined) { bad++; console.log('FAIL no names'); }
// kept for the next start: the disc's own only, and not for another disc or from a damaged file
const os = require('node:os'), store = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'quick-')), 'names.json');
const body = "return { species: id => 'S' + id, move: id => 'M' + id, item: id => id === 9 ? undefined : 'I' + id };";
const start = () => { quick.teach({ _extensions: {} }, src, store); reads = 0; return make(body)(); };
const expect = (what, names, want) => { if (names !== want) { bad++; console.log('FAIL', what, names, want); } };
let n = start(); expect('first', n.species(133) + n.move(33) + n.item(9) + reads, 'S133M33undefined1');
n = start(); expect('kept', n.species(133) + n.move(33) + reads, 'S133M330');
n = start(); expect('a pack', n.species(252) + reads, 'S2521'); n = start(); expect('a pack again', n.species(252) + reads, 'S2521');
n = start(); expect('no name isn\'t kept', String(n.item(9)) + reads, 'undefined1');
fs.writeFileSync(store, '{"half'); n = start(); expect('damaged', n.species(133) + reads, 'S1331'); n = start(); expect('mended', n.species(133) + reads, 'S1330');
quick.teach({ _extensions: {} }, src, store); let looked = 0;
expect('another disc', quick.remember(() => process.argv[1].replace('quick_test', 'words_test'), 'species', 133, () => (looked++, 'Other')) + looked, 'Other1');
expect('no disc', quick.remember(() => { throw new Error('none'); }, 'species', 133, () => 'Plain'), 'Plain');
fs.rmSync(path.dirname(store), { recursive: true });
console.log(bad ? `${bad} failed` : `ok: the same ${said} messages, and no name read without need`);
process.exit(bad ? 1 : 0);
