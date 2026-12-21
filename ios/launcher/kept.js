'use strict';
// What takes the launcher long to work out and always comes out the same, kept in one file: the later generations' faces,
// sprites and icons as the game takes them, made from their pictures (pokemon-packs.js). With every generation on that is
// more than a minute's work on a phone, before every game. Each thing kept is named by a hash of what it is made from.
//   the file: for each, 20 bytes of hash, its length (u32), and it. One cut short at the end is written over.
const fs = require('node:fs'), path = require('node:path'), crypto = require('node:crypto'), v8 = require('node:v8');
const MOST = 160 << 20;   // a file grown past this (other models, over and over) starts again

let fd = null, end = 0;
const places = new Map();

function close() { if (fd !== null) fs.closeSync(fd); fd = null; end = 0; places.clear(); }
function open(file) {
  close();
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fd = fs.openSync(file, fs.existsSync(file) ? 'r+' : 'w+');
  const size = fs.fstatSync(fd).size, head = Buffer.alloc(24);
  if (size > MOST) { fs.ftruncateSync(fd, 0); return; }
  while (end + 24 <= size && fs.readSync(fd, head, 0, 24, end) === 24) {
    const length = head.readUInt32LE(20);
    if (end + 24 + length > size) break;
    places.set(head.toString('latin1', 0, 20), { at: end + 24, length });
    end += 24 + length;
  }
}

function name(what, inputs) {
  const hash = crypto.createHash('sha1').update(what);
  for (const each of inputs) hash.update(each ? `,${each.length},` : ',-,').update(each || '');
  return hash.digest();
}

// make()'s answer to these inputs (Buffers, or null), from the file if it was made before
function keep(what, inputs, make) {
  if (fd === null) return make();
  const id = name(what, inputs), text = id.toString('latin1'), place = places.get(text);
  if (place) {
    const bytes = Buffer.alloc(place.length);
    if (fs.readSync(fd, bytes, 0, place.length, place.at) === place.length) try { return v8.deserialize(bytes); } catch (_) { /* made again */ }
  }
  const made = make(), bytes = v8.serialize(made), head = Buffer.alloc(24);
  id.copy(head); head.writeUInt32LE(bytes.length, 20);
  try {
    fs.writeSync(fd, Buffer.concat([head, bytes]), 0, 24 + bytes.length, end);
    places.set(text, { at: end + 24, length: bytes.length });
    end += 24 + bytes.length;
  } catch (_) { /* no room: it is made again next time */ }
  return made;
}

// The launcher's file with these of its functions asking here first. Its own calls between them do too, so it is done as the
// file is read: the launcher's copy of it stays as it is.
const ADDED = `
;(kept => {
  const sprite = spriteFile, icon = boxIcon, cry = readCry;
  const readers = new Map([[decodePng, 'plain'], [threeDsFace, '3ds'], [battleRevolutionFace, 'pbr']]);
  spriteFile = (kind, header, png, shinyPng = null, read = decodePng) => {
    if (!readers.has(read)) return sprite(kind, header, png, shinyPng, read);
    const { file, scale } = kept.keep('sprite ' + kind + ' ' + readers.get(read), [header, png, shinyPng], () => {
      const file = sprite(kind, header, png, shinyPng, read);
      return { file, scale: HD_SPRITES.get(file)?.scale || 0 };
    });
    if (scale) HD_SPRITES.set(file, { kind, png, shinyPng: kind === 'face' ? shinyPng : null, read, scale });
    return file;
  };
  boxIcon = (png, shinyPng = null) => kept.keep('icon', [png, shinyPng], () => icon(png, shinyPng));
  readCry = file => kept.keep('cry', [file], () => cry(file));
})(require(${JSON.stringify(__filename)}));
`;
// (a cry's samples go into the game's file one at a time there: a minute of sound is a few seconds' work)
const SLOW = 'each.cry.samples.forEach((value, i) => samples.writeInt16BE(value, i * 2));';
const QUICK = '{ const from = each.cry.samples; Buffer.from(from.buffer, from.byteOffset, from.byteLength).copy(samples); samples.swap16(); }';
function teach(Module, packsFile) {
  const read = Module._extensions['.js'];
  Module._extensions['.js'] = (module, file) => {
    if (path.resolve(file) !== path.resolve(packsFile)) return read(module, file);
    const text = fs.readFileSync(file, 'utf8');
    for (const one of ['spriteFile', 'boxIcon', 'readCry']) if (!text.includes(`\nfunction ${one}(`)) return read(module, file);   // another version of it
    module._compile(text.replace(SLOW, QUICK) + ADDED, file);
  };
}

module.exports = { open, close, keep, teach };
