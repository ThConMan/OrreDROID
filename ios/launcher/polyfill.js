'use strict';
// What Orre Launcher uses of newer versions of Node than the phone's (18), and of WebAssembly, which an iPhone app
// cannot have. Loaded first in the main program and in each of its workers.
const net = require('./net'), zlib = require('node:zlib');
for (const [name, value] of [['fetch', net.fetch], ['Response', net.Response], ['Headers', net.Headers], ['WebSocket', require('ws')]])
  Object.defineProperty(globalThis, name, { value, writable: true, configurable: true });

if (!zlib.crc32) {
  const table = new Int32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; table[n] = c; }
  zlib.crc32 = (data, value = 0) => {
    const bytes = typeof data === 'string' ? Buffer.from(data) : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    let crc = ~value;
    for (let i = 0; i < bytes.length; i++) crc = table[(crc ^ bytes[i]) & 255] ^ (crc >>> 8);
    return ~crc >>> 0;
  };
}
const threads = require('node:worker_threads'), { Worker } = threads;
threads.Worker = class extends Worker {
  constructor(file, options = {}) { super(file, { ...options, execArgv: [...(options.execArgv || []), '--require', __filename] }); }
};

// The phone's Node is built without Unicode's tables (ICU): \p{...} in a pattern is an error there, letters keep their
// accents through normalize, and numbers and names are not written or sorted as in a language
if (typeof Intl === 'undefined') {
  const { L, N, apart } = require('./letters'), Module = require('node:module');
  const compile = Module.prototype._compile;
  Module.prototype._compile = function (source, file) {
    return compile.call(this, source.includes('\\p{') ? source.replace(/\\p\{([LN])\}/g, (_, kind, at) => {
      const line = source.slice(source.lastIndexOf('\n', at) + 1, at).replace(/\\./g, '');
      const list = kind === 'L' ? L : N;
      return line.lastIndexOf('[') > line.lastIndexOf(']') ? list : `[${list}]`;
    }) : source, file);
  };
  const define = (on, name, value) => Object.defineProperty(on, name, { value, writable: true, configurable: true });
  const together = new Map(Object.entries(apart).map(([one, parts]) => [parts, one]));
  define(String.prototype, 'normalize', function normalize(form = 'NFC') {
    const parts = Array.from(String(this), c => apart[c] || c).join('');
    if (form === 'NFD' || form === 'NFKD') return parts;
    let out = '';
    for (const c of parts) {   // a mark joins the letter before it, when there is such a letter
      const last = Array.from(out.slice(-2)).pop() || '', whole = together.get((apart[last] || last) + c);
      out = whole ? out.slice(0, out.length - last.length) + whole : out + c;
    }
    return out;
  });
  const plain = text => String(text).normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();
  const number = text => text.split(/(\d+)/);
  define(String.prototype, 'localeCompare', function localeCompare(other, _language, options = {}) {
    const a = String(this), b = String(other), x = plain(a), y = plain(b);
    if (options.numeric) {
      const p = number(x), q = number(y);
      for (let i = 0; i < p.length && i < q.length; i++) if (p[i] !== q[i]) return i % 2 ? Number(p[i]) - Number(q[i]) || (p[i] < q[i] ? -1 : 1) : p[i] < q[i] ? -1 : 1;
      if (p.length !== q.length) return p.length - q.length;
    } else if (x !== y) return x < y ? -1 : 1;
    if (options.sensitivity === 'base' || a === b) return 0;
    return a < b ? 1 : -1;   // (small letters before capitals)
  });
  define(Number.prototype, 'toLocaleString', function toLocaleString(_language, { maximumFractionDigits = 3 } = {}) {
    const value = Number(this);
    if (!Number.isFinite(value)) return String(value);
    const [whole, part] = String(Number(value.toFixed(maximumFractionDigits))).split('.');
    return whole.replace(/\B(?=(\d{3})+$)/g, ',') + (part ? `.${part}` : '');
  });
  // Node's own then reads only UTF-8 and UTF-16, and refuses { fatal }
  const Decoder = globalThis.TextDecoder, { isUtf8 } = require('node:buffer');
  define(globalThis, 'TextDecoder', class TextDecoder {
    constructor(label = 'utf-8', { fatal = false, ignoreBOM = false } = {}) {
      const name = String(label).trim().toLowerCase();
      this.latin = /^(latin1|iso-8859-1|ascii|us-ascii|windows-1252)$/.test(name);
      this.fatal = fatal;
      this.inner = this.latin ? null : new Decoder(label, { ignoreBOM });
      this.encoding = this.latin ? 'windows-1252' : this.inner.encoding;
      this.kept = Buffer.alloc(0);
    }
    decode(input = new Uint8Array(0), options = {}) {
      const bytes = ArrayBuffer.isView(input) ? Buffer.from(input.buffer, input.byteOffset, input.byteLength) : Buffer.from(input);
      if (this.latin) return bytes.toString('latin1');
      if (this.fatal && this.encoding === 'utf-8') {
        const all = Buffer.concat([this.kept, bytes]);
        let end = all.length;
        if (options.stream) {   // a letter cut at the end waits for its other bytes
          for (let back = 1; back <= 3 && back <= all.length; back++) {
            const byte = all[all.length - back];
            if ((byte & 0xC0) === 0x80) continue;
            if (byte >= 0xC0 && back < (byte >= 0xF0 ? 4 : byte >= 0xE0 ? 3 : 2)) end = all.length - back;
            break;
          }
        }
        this.kept = Buffer.from(all.subarray(end));
        if (!isUtf8(all.subarray(0, end))) { this.kept = Buffer.alloc(0); throw Object.assign(new TypeError('The encoded data was not valid for encoding utf-8'), { code: 'ERR_ENCODING_INVALID_ENCODED_DATA' }); }
      }
      return this.inner.decode(input, options);
    }
  });
}
