// Writes ios/launcher/letters.js, what the phone's Node lacks of Unicode (run with any ordinary Node): node tools/ios_letters.js
const ranges = test => {
  const out = [], hex = n => `\\u{${n.toString(16)}}`;
  for (let n = 0, from = -1; n <= 0x110000; n++) {
    const on = n < 0x110000 && !(n >= 0xD800 && n < 0xE000) && test.test(String.fromCodePoint(n));
    if (on && from < 0) from = n;
    if (!on && from >= 0) { out.push(from === n - 1 ? hex(from) : `${hex(from)}-${hex(n - 1)}`); from = -1; }
  }
  return out.join('');
};
const apart = {};
for (const [from, to] of [[0xA0, 0x24F], [0x1E00, 0x1EFF], [0x3040, 0x30FF]])
  for (let n = from; n <= to; n++) { const c = String.fromCodePoint(n), d = c.normalize('NFD'); if (d !== c) apart[c] = d; }
require('node:fs').writeFileSync(require('node:path').join(__dirname, '../ios/launcher/letters.js'), `'use strict';
// Made by tools/ios_letters.js: \\p{L} and \\p{N} spelled out, and accented letters taken apart (Latin and kana)
module.exports = ${JSON.stringify({ L: ranges(/\p{L}/u), N: ranges(/\p{N}/u), apart }, null, 1)};
`);
