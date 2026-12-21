'use strict';
// Reading a zip file, an entry at a time.
const fs = require('node:fs'), zlib = require('node:zlib');
const stop = message => Object.assign(new Error(message), { said: true });

// A zip's entries from its central directory. (For zips under 4 GiB and 65,535 files; `what` names one in messages.)
function entries(fd, what) {
  const { size } = fs.fstatSync(fd), tail = Buffer.alloc(Math.min(size, 65557));
  fs.readSync(fd, tail, 0, tail.length, size - tail.length);
  const end = tail.lastIndexOf(Buffer.from('PK\x05\x06', 'latin1'));
  if (end < 0) throw stop(`The ${what} is damaged.`);
  const count = tail.readUInt16LE(end + 10), length = tail.readUInt32LE(end + 12), at = tail.readUInt32LE(end + 16);
  if (count === 0xFFFF || at === 0xFFFFFFFF) throw stop(`The ${what} is too big to read here.`);
  const list = Buffer.alloc(length), out = [];
  fs.readSync(fd, list, 0, length, at);
  for (let p = 0; p + 46 <= length && list.readUInt32LE(p) === 0x02014B50;) {
    const name = list.readUInt16LE(p + 28), extra = list.readUInt16LE(p + 30), note = list.readUInt16LE(p + 32);
    out.push({ method: list.readUInt16LE(p + 10), packed: list.readUInt32LE(p + 20), size: list.readUInt32LE(p + 24),
      crc: list.readUInt32LE(p + 16), at: list.readUInt32LE(p + 42), name: list.toString('utf8', p + 46, p + 46 + name) });
    p += 46 + name + extra + note;
  }
  return out;
}

async function unpack(fd, entry, target, what) {
  const head = Buffer.alloc(30);
  fs.readSync(fd, head, 0, 30, entry.at);
  const start = entry.at + 30 + head.readUInt16LE(26) + head.readUInt16LE(28);
  const bytes = Buffer.alloc(entry.packed);
  if (fs.readSync(fd, bytes, 0, entry.packed, start) !== entry.packed) throw stop(`The ${what} is cut short.`);
  const data = entry.method === 0 ? bytes : entry.method === 8 ? await new Promise((resolve, reject) =>
    zlib.inflateRaw(bytes, { maxOutputLength: entry.size || 1 }, (error, out) => error ? reject(error) : resolve(out))) : null;
  if (!data || data.length !== entry.size) throw stop(`The ${what} is damaged.`);
  // written beside and moved into place: a patch's image replaces the pack's whole, never half written
  await fs.promises.writeFile(`${target}.part`, data);
  await fs.promises.rename(`${target}.part`, target);
}

module.exports = { entries, unpack };
