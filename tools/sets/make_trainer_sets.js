#!/usr/bin/env node
// host/trainer_sets.h: the moves Difficulty's Showdown sets give trainers' Pokemon (host/randomizer.c), each species' moves
// as Pokemon Showdown's players use them most, with the level each is learned at.
//   tools/sets/fetch_stats.sh STATS
//   NODE_PATH=<a node_modules with pokemon-showdown> node tools/sets/make_trainer_sets.js STATS > host/trainer_sets.h
//
// Each species' moves, most used first:
//   1. Smogon's usage statistics (smogon.com/stats, the formats and months tools/sets/stats.txt lists): the share of its
//      sets with each move, over every tier of its generation it was played in. Colosseum's battles are double battles,
//      so its table puts a species' doubles use (Doubles OU, VGC, Orre Colosseum) first where there is enough of it,
//      mixed with its singles use; XD's battles are single battles, so its table has singles use alone.
//   2. Pokemon Showdown's random battle sets for its generation (data/random-battles/genN/sets.json, MIT): the share of
//      its sets with each move.
//   3. the same of the Pokemon it evolves into (nearest first), then of those it evolves from.
//   4. last, a handful of sets (a raw count under RELIABLE) of its own, then of those.
// A move goes in only if the species could know it in its generation: a level-up move (its own, or of a Pokemon it
// evolves from) from the level it is learned at, and a TM, HM, tutor or egg move at any level (Showdown's learnsets, MIT;
// event moves left out). Hidden Power, Return and Frustration are left out: a trainer's Pokemon has its own fixed IVs
// and friendship, so they would not be the moves those sets mean.
//
// The generation of a species' data is its own: the first three generations' Pokemon are the third's (Ruby and
// Sapphire's, as the games are), Diamond and Pearl's the fourth's, generations 5 and 6's the sixth's (X and Y's), and
// generation 7's its own; each form with stats of its own (src/form-rows.js in the launcher) its generation's. That is
// the table for the games' own rules; there is one for each later generation's battle rules too (the launcher's Battle
// rules), where no species' data is older than the rules': under Diamond and Pearl's (the physical/special split) the
// first three generations' Pokemon are the fourth's, under X and Y's every Pokemon up to generation 6 is the sixth's,
// and under Sun and Moon's every Pokemon is the seventh's (host/randomizer.c picks the table, set_era).
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { Dex, toID } = require('pokemon-showdown');

const STATS = process.argv[2];
if (!STATS) throw new Error('usage: make_trainer_sets.js STATS-DIRECTORY');
const MAX_MOVES = 12;        // moves kept for each species (the game takes the first four it can at the level)
const RELIABLE = 100;        // a species' raw count in a generation's statistics for its use there to come first
const LEAST_SHARE = 0.02;    // moves on fewer of its sets than this are left out of its own use
const DOUBLES_WEIGHT = 0.6;  // Colosseum: its doubles use, mixed with its singles use
const LEFT_OUT = new Set(['hiddenpower', 'return', 'frustration', 'struggle']);

const SINGLES = {
  3: ['ou', 'ubers', 'uu', 'uubl', 'ru', 'nu', 'pu', 'zu', 'lc', 'bl', 'frlgou'],
  4: ['ou', 'ubers', 'uu', 'nu', 'pu', 'zu', 'lc'],
  6: ['ou', 'ubers', 'uu', 'ru', 'nu', 'pu', 'zu', 'lc'],
  7: ['ou', 'ubers', 'uu', 'ru', 'nu', 'pu', 'zu', 'lc', 'nfe']
};
const DOUBLES = { 3: ['doublesou', 'orrecolosseum'], 4: ['doublesou', 'vgc2009', 'vgc2010'], 6: ['doublesou', 'vgc2014', 'vgc2015', 'vgc2016'],
  7: ['doublesou', 'vgc2017', 'vgc2018', 'vgc2019'] };

// the forms with stats of their own, by their row in the game (Colosseum's numbers), as the launcher numbers them
// (src/form-rows.js), with their generation
const FORMS = [
  ...['Deoxys-Attack', 'Deoxys-Defense', 'Deoxys-Speed'].map((name, i) => [748 + i, name, 3]),
  ...['Wormadam-Sandy', 'Wormadam-Trash', 'Rotom-Heat', 'Rotom-Wash', 'Rotom-Frost', 'Rotom-Fan', 'Rotom-Mow', 'Giratina-Origin',
    'Shaymin-Sky'].map((name, i) => [751 + i, name, 4]),
  ...['Basculin-Blue-Striped', 'Tornadus-Therian', 'Thundurus-Therian', 'Landorus-Therian', 'Kyurem-Black', 'Kyurem-White', 'Meowstic-F',
    'Pumpkaboo-Small', 'Pumpkaboo-Large', 'Pumpkaboo-Super', 'Gourgeist-Small', 'Gourgeist-Large', 'Gourgeist-Super', 'Hoopa-Unbound']
    .map((name, i) => [760 + i, name, 6]),
  ...['Rattata', 'Raticate', 'Raichu', 'Sandshrew', 'Sandslash', 'Vulpix', 'Ninetales', 'Diglett', 'Dugtrio', 'Meowth', 'Persian',
    'Geodude', 'Graveler', 'Golem', 'Grimer', 'Muk', 'Exeggutor', 'Marowak'].map((name, i) => [774 + i, name + '-Alola', 7]),
  ...['Lycanroc-Midnight', 'Lycanroc-Dusk', 'Rockruff-Dusk', 'Oricorio-Pom-Pom', "Oricorio-Pa'u", 'Oricorio-Sensu', 'Necrozma-Dusk-Mane',
    'Necrozma-Dawn-Wings', 'Zygarde-10%', 'Greninja-Bond'].map((name, i) => [878 + i, name, 7])
];
const FORM_KEY = 1000;   // a form's key: this plus its row
const generationOf = national => national <= 386 ? 3 : national <= 493 ? 4 : national <= 721 ? 6 : 7;

// ---- usage: each generation's singles and doubles, species id -> { raw, moves: Map(move id -> share) } ----
const files = fs.readdirSync(STATS).filter(name => name.endsWith('.json'));
function usage(generation, tiers) {
  const sums = new Map();
  for (const tier of tiers) {
    for (const name of files.filter(each => each.endsWith(`-gen${generation}${tier}.json`)).sort()) {
      const data = JSON.parse(fs.readFileSync(path.join(STATS, name), 'utf8')).data;
      for (const [species, entry] of Object.entries(data)) {
        const id = toID(species), sets = Object.values(entry.Abilities || {}).reduce((a, b) => a + b, 0);
        if (!sets) continue;
        const sum = sums.get(id) || { raw: 0, sets: 0, moves: new Map() };
        sum.raw += entry['Raw count'] || 0;
        sum.sets += sets;
        for (const [move, weight] of Object.entries(entry.Moves || {})) {
          const id2 = move.startsWith('hiddenpower') ? 'hiddenpower' : move;
          if (id2) sum.moves.set(id2, (sum.moves.get(id2) || 0) + weight);
        }
        sums.set(id, sum);
      }
    }
  }
  for (const sum of sums.values()) for (const [move, weight] of sum.moves) sum.moves.set(move, weight / sum.sets);
  return sums;
}
// ---- random battle sets: species id -> Map(move id -> share of its sets) ----
function randomSets(generation) {
  const file = path.join(path.dirname(require.resolve('pokemon-showdown/package.json')), 'dist', 'data', 'random-battles', `gen${generation}`, 'sets.json');
  const out = new Map();
  for (const [id, entry] of Object.entries(JSON.parse(fs.readFileSync(file, 'utf8')))) {
    const shares = new Map();
    for (const set of entry.sets) for (const move of set.movepool) {
      const id2 = move.startsWith('hiddenpower') ? 'hiddenpower' : move;
      shares.set(id2, (shares.get(id2) || 0) + 1 / entry.sets.length);
    }
    out.set(id, shares);
  }
  return out;
}

const generations = {};
for (const g of [3, 4, 6, 7]) {
  generations[g] = { dex: Dex.mod(`gen${g}`), singles: usage(g, SINGLES[g]), doubles: usage(g, DOUBLES[g]), random: randomSets(g) };
}

// ---- what a species could know in its generation: move id -> the level it is learned at (0: any) ----
function learnable(g, species) {
  const { dex } = generations[g];
  const out = new Map();
  const add = (move, level) => { if (!out.has(move) || out.get(move) > level) out.set(move, level); };
  if (species.id === 'smeargle') {   // Sketch: any move of its generation it can copy
    for (const move of dex.moves.all()) if (move.gen <= g && !move.flags.nosketch && !move.isZ && !move.isMax && move.num > 0) add(move.id, 0);
    return out;
  }
  const regional = species.forme && /Alola/.test(species.forme);
  const chain = [];
  for (let s = species; s && s.exists; s = s.prevo ? dex.species.get(s.prevo) : null) {
    chain.push(s);
    if (s.forme && !regional && s.baseSpecies !== s.name) chain.push(dex.species.get(s.baseSpecies));   // a form's own, then its base's
  }
  for (const s of chain) {
    const data = dex.species.getLearnsetData(s.id);
    for (const [move, sources] of Object.entries(data?.learnset || {})) {
      for (const source of sources) {
        const gen = Number(source[0]), kind = source[1];
        if (!(gen >= 3 && gen <= g)) continue;
        if (kind === 'L') add(move, Math.max(1, parseInt(source.slice(2), 10) || 1));
        else if ('MTER'.includes(kind)) add(move, 0);
      }
    }
  }
  for (const move of [...out.keys()]) {
    const m = dex.moves.get(move);
    if (!m.exists || m.gen > g || LEFT_OUT.has(m.id) || m.isZ || m.isMax) out.delete(move);
  }
  return out;
}

// ---- each species' moves, most used first ----
function relatives(g, species) {
  const { dex } = generations[g];
  const later = [], earlier = [];
  let level = species.evos.map(name => dex.species.get(name));
  while (level.length) { later.push(...level); level = level.flatMap(s => s.evos.map(name => dex.species.get(name))); }
  for (let s = species.prevo ? dex.species.get(species.prevo) : null; s && s.exists; s = s.prevo ? dex.species.get(s.prevo) : null) earlier.push(s);
  return [...later, ...earlier].filter(s => s.exists && s.gen <= g);
}
function ranked(g, species, doubles) {
  const gen = generations[g];
  const legal = learnable(g, species);
  const order = [], seen = new Set();
  const take = (shares, least, from) => {
    if (!shares) return;
    for (const [move, share] of [...shares].sort((a, b) => b[1] - a[1] || (a[0] < b[0] ? -1 : 1))) {
      if (share < least || seen.has(move) || !legal.has(move)) continue;
      seen.add(move);
      order.push({ move, share, level: legal.get(move), from });
    }
  };
  const own = (id) => {
    const singles = gen.singles.get(id), dbl = doubles ? gen.doubles.get(id) : null;
    if (dbl && dbl.raw >= RELIABLE) {
      const mixed = new Map();
      for (const [move, share] of dbl.moves) mixed.set(move, DOUBLES_WEIGHT * share);
      if (singles && singles.raw >= RELIABLE) for (const [move, share] of singles.moves) mixed.set(move, (mixed.get(move) || 0) + (1 - DOUBLES_WEIGHT) * share);
      else for (const [move, share] of dbl.moves) mixed.set(move, share);
      return { shares: mixed, reliable: true };
    }
    if (singles && singles.raw >= RELIABLE) return { shares: singles.moves, reliable: true };
    return { shares: singles?.moves, reliable: false };
  };
  // a species' own use where there is enough of it, then its random battle sets, then its relatives' (enough use, random
  // battle sets); only then what little use there is of it and of them (a handful of sets, often odd ones)
  const mine = own(species.id), kin = relatives(g, species).map(other => ({ other, use: own(other.id) }));
  if (mine.reliable) take(mine.shares, LEAST_SHARE, 'usage');
  take(gen.random.get(species.id), 0, 'random battles');
  for (const { other, use } of kin) {
    if (use.reliable) take(use.shares, LEAST_SHARE, other.name);
    take(gen.random.get(other.id), 0, other.name);
  }
  if (!mine.reliable) take(mine.shares, LEAST_SHARE, 'usage (little)');
  for (const { other, use } of kin) if (!use.reliable) take(use.shares, LEAST_SHARE, `${other.name} (little)`);
  return order.slice(0, MAX_MOVES);
}

// ---- the tables: one for each era of rules (the games' own, generation 3, then 4, 6 and 7's) ----
const ERAS = [3, 4, 6, 7];
const entries = [];
for (let national = 1; national <= 807; national++) {
  const g = generationOf(national);
  const species = generations[g].dex.species.all().find(s => s.num === national && !s.forme);
  if (!species) throw new Error(`no species ${national}`);
  entries.push({ key: national, name: species.name, g });
}
for (const [row, name, g] of FORMS) {
  const species = generations[g].dex.species.get(name);
  if (!species.exists) throw new Error(`no ${name}`);
  entries.push({ key: FORM_KEY + row, name: species.name, g });
}

function table(doubles, era) {
  const lines = [], index = [];
  let first = 0, empty = 0;
  for (const entry of entries) {
    const g = Math.max(entry.g, era), gen = generations[g];
    const species = gen.dex.species.get(entry.name);
    if (!species.exists) throw new Error(`no ${entry.name} in generation ${g}`);
    const moves = ranked(g, species, doubles);
    if (!moves.length) { empty++; continue; }
    index.push(`    { ${entry.key}, ${first}, ${moves.length} },   /* ${entry.name} (${moves[0].from}) */`);
    lines.push(`    /* ${entry.name} */ ` + moves.map(m => `{ ${gen.dex.moves.get(m.move).num}, ${m.level}, ${Math.min(100, Math.round(m.share * 100))} }`).join(', ') + ',');
    lines.push(`    /*   ${moves.map(m => gen.dex.moves.get(m.move).name + (m.level ? ` (Lv ${m.level})` : '')).join(', ')} */`);
    first += moves.length;
  }
  if (first > 0xFFFF) throw new Error('a table past u16');
  return { index, lines, count: first, empty };
}

const tables = { singles: {}, doubles: {} };
for (const era of ERAS) { tables.singles[era] = table(false, era); tables.doubles[era] = table(true, era); }
const emit = (kind) => [
  ...ERAS.flatMap(era => [
    `static const TrainerSetSpecies ts_species_${era}[] = {`, ...tables[kind][era].index, '};',
    `static const TrainerSetMove ts_moves_${era}[] = {`, ...tables[kind][era].lines, '};']),
  'static const TrainerSetTable ts_tables[] = {',
  ...ERAS.map(era => `    { ${era}, ts_species_${era}, sizeof ts_species_${era} / sizeof *ts_species_${era}, ts_moves_${era} },`),
  '};'
];
const out = [
  '/* generated by tools/sets/make_trainer_sets.js from Smogon\'s usage statistics (tools/sets/stats.txt) and Pokemon Showdown\'s',
  ' * learnsets and random battle sets (pokemon-showdown, MIT): do not edit.',
  ' * Each species\' moves, most used first: its National Pokedex number, or TS_FORM_KEY + the row of a form with stats of its',
  ' * own (Colosseum\'s numbers, the launcher\'s src/form-rows.js), then where its moves start and how many. A move is its',
  ' * National number (Showdown\'s), the level it is learned at (0: any, a TM, HM, tutor or egg move) and the share of sets',
  ' * with it, in percent (100 at most; random battle and relatives\' shares come after the species\' own use). */',
  `enum { TS_FORM_KEY = ${FORM_KEY} };`,
  'typedef struct { u16 key, first; u8 count; } TrainerSetSpecies;',
  'typedef struct { u16 move; u8 level, share; } TrainerSetMove;',
  '/* a table for each era of battle rules: the games\' own (3), and generation 4, 6 and 7\'s, where no species\' data is',
  ' * older than the rules\' */',
  'typedef struct { u8 era; const TrainerSetSpecies* species; u32 count; const TrainerSetMove* moves; } TrainerSetTable;',
  '#if COLO_XD   /* single battles: singles use */',
  ...emit('singles'),
  '#else   /* double battles: doubles use first, where there is enough of it */',
  ...emit('doubles'),
  '#endif',
  ''
];
process.stdout.write(out.join('\n'));
for (const era of ERAS) {
  const s = tables.singles[era], d = tables.doubles[era];
  process.stderr.write(`rules ${era}: singles ${s.index.length} species, ${s.count} moves (${s.empty} with none); ` +
    `doubles ${d.index.length} species, ${d.count} moves (${d.empty} with none)\n`);
}
