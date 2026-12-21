'use strict';
// Battle Revolution's and the 3DS games' Pokémon models. Orre Launcher makes them from the player's own disc and ROM with
// Python, which a phone lacks, so they're made on a computer and copied here: tools/models_zip.py puts that computer's
// in one zip, and this unpacks it to where the launcher keeps its own.
const fs = require('node:fs'), path = require('node:path');
const { isMainThread, parentPort, workerData, Worker } = require('node:worker_threads');
const { entries, unpack } = require('./zip');

const FOLDERS = ['battle-revolution/models', 'usum-models/models', 'usum-models/item-icons', 'kept'];
const PLACE = /^(?:kept\/pictures-[\w.-]+\.bin|(?:battle-revolution\/models|usum-models\/(?:models|item-icons))\/(?:[\w-][\w.-]*\/)*[\w-][\w.-]*)$/;

async function unpackAll(file, data, say) {
  const incoming = path.join(data, 'models-incoming'), fd = fs.openSync(file, 'r');
  try {
    const jobs = entries(fd, 'models file').filter(entry => !entry.name.endsWith('/') && PLACE.test(entry.name));
    if (!jobs.some(entry => /\/models\/\d+\/(?:.*\/)?model\.pkx$/.test(entry.name))) throw new Error('This zip has no Pokémon models in it. Make it on your computer with OrreiOS\'s models tool.');
    const size = jobs.reduce((sum, entry) => sum + entry.size, 0), room = fs.statfsSync(data);
    if (room.bavail * room.bsize < size + (200 << 20)) throw new Error(`There isn't enough room on this phone: the models need ${(size / 1e9).toFixed(1)} GB.`);
    fs.rmSync(incoming, { recursive: true, force: true });
    const made = new Set();
    let done = 0, last = 0;
    for (const entry of jobs) {
      const target = path.join(incoming, entry.name), folder = path.dirname(target);
      if (!made.has(folder)) { fs.mkdirSync(folder, { recursive: true }); made.add(folder); }
      await unpack(fd, entry, target, 'models file');
      done += entry.size;
      if (Date.now() - last > 200) { last = Date.now(); say(done / size); }
    }
    // each set takes the place of the one before it only once everything is unpacked
    for (const folder of FOLDERS) {
      const from = path.join(incoming, folder), to = path.join(data, folder);
      if (!fs.existsSync(from)) continue;
      fs.rmSync(to, { recursive: true, force: true });
      fs.mkdirSync(path.dirname(to), { recursive: true });
      fs.renameSync(from, to);
    }
  } finally {
    fs.closeSync(fd);
    fs.rmSync(incoming, { recursive: true, force: true });
  }
}

// How many Pokémon have models here
function state(data) {
  const count = folder => {
    try { return fs.readdirSync(path.join(data, folder)).filter(name => /^\d+$/.test(name) && fs.existsSync(path.join(data, folder, name, 'model.pkx'))).length; }
    catch { return 0; }
  };
  return { battleRevolution: count(FOLDERS[0]), ds: count(FOLDERS[1]) };
}

function bring(file, data, say) {
  return new Promise((resolve, reject) => {
    const worker = new Worker(__filename, { workerData: { models: { file, data } } });
    worker.on('message', message => message.error ? reject(new Error(message.error)) : message.done ? resolve() : say(message.part));
    worker.on('error', reject);
    worker.on('exit', () => reject(new Error('The models file could not be unpacked.')));
  });
}

// --- A game with every model has nearly a gigabyte of them, which the launcher reads, joins and writes to one file for the
// game. Here it only notes which files they are, and they go through a few megabytes at a time as that file is written.
class FileBytes { constructor(file, length) { this.file = file; this.length = length; } }
class Joined { constructor(parts, length) { this.parts = parts; this.length = length; } }
const parts = each => each instanceof Joined ? each.parts : [each];
const STEP = 4 << 20;

function writeJoined(file, joined) {
  const out = fs.openSync(file, 'w'), space = Buffer.allocUnsafe(STEP);
  let have = 0;
  const flush = () => { for (let at = 0; at < have;) at += fs.writeSync(out, space, at, have - at); have = 0; };
  try {
    for (const part of joined.parts) {
      const from = part instanceof FileBytes ? fs.openSync(part.file, 'r') : null;
      try {
        for (let at = 0; at < part.length;) {
          if (have === STEP) flush();
          const n = Math.min(STEP - have, part.length - at);
          const got = from === null ? part.copy(space, have, at, at + n) : fs.readSync(from, space, have, n, at);
          if (!got) throw new Error(`${part.file} is cut short`);
          at += got; have += got;
        }
      } finally { if (from !== null) fs.closeSync(from); }
    }
    flush();
  } finally { fs.closeSync(out); }
}

function lighten(packs, data) {
  const folder = path.join(data, path.sep), read = fs.readFileSync, write = fs.writeFileSync, concat = Buffer.concat;
  for (const name of ['generationPokemon', 'ownModels', 'formModels']) {
    const whole = packs[name];
    packs[name] = (...args) => {
      fs.readFileSync = (file, ...rest) => typeof file === 'string' && !rest.length && file.endsWith('.pkx') && file.startsWith(folder)
        ? new FileBytes(file, fs.statSync(file).size) : read(file, ...rest);
      try { return whole(...args); } finally { fs.readFileSync = read; }
    };
  }
  const compile = packs.compileWithin;
  packs.compileWithin = (...args) => {
    Buffer.concat = (list, total) => {
      const length = list.reduce((sum, each) => sum + each.length, 0);
      if (length < 65536 && total === undefined && list.every(Buffer.isBuffer)) return concat(list);
      return new Joined(list.flatMap(parts).filter(each => each.length), length);
    };
    try { return compile(...args); } finally { Buffer.concat = concat; }
  };
  fs.writeFileSync = (file, bytes, ...rest) => bytes instanceof Joined ? writeJoined(file, bytes) : write(file, bytes, ...rest);
}

module.exports = { state, bring, lighten };
if (!isMainThread && workerData?.models)
  unpackAll(workerData.models.file, workerData.models.data, part => parentPort.postMessage({ part }))
    .then(() => parentPort.postMessage({ done: true }), error => parentPort.postMessage({ error: error.message }));
