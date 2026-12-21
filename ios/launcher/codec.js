// Electron passes structured clones between the launcher's main program and its pages. Here the two talk over HTTP,
// so a message is a JSON text with its binary pieces after it: [u32 length of the text][text][bytes].
// Used by both sides: Node requires it, a page loads it as a script.
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.OrreCodec = factory();
})(typeof self === 'undefined' ? this : self, () => {
  const ARRAYS = ['Uint8Array', 'Int8Array', 'Uint8ClampedArray', 'Uint16Array', 'Int16Array', 'Uint32Array', 'Int32Array',
    'Float32Array', 'Float64Array', 'BigInt64Array', 'BigUint64Array', 'DataView'];
  const TYPES = Object.fromEntries(ARRAYS.map(name => [name, globalThis[name]]));
  const TAG = '$orre';

  // `text` maps each string (the pages see the launcher's own image addresses as this server's)
  function encode(value, text) {
    const pieces = [], seen = new Set();
    let size = 0;
    function bytes(piece) {
      size = (size + 7) & ~7;   // typed arrays need aligned starts
      const at = size;
      pieces.push({ at, piece });
      size += piece.byteLength;
      return at;
    }
    function walk(v) {
      if (v === undefined) return { [TAG]: 'undefined' };
      if (typeof v === 'number' && (!Number.isFinite(v) || Object.is(v, -0))) return { [TAG]: 'number', v: Object.is(v, -0) ? '-0' : String(v) };
      if (typeof v === 'bigint') return { [TAG]: 'bigint', v: String(v) };
      if (typeof v === 'function' || typeof v === 'symbol') throw new Error('An object could not be cloned.');
      if (typeof v === 'string') return text ? text(v) : v;
      if (v === null || typeof v !== 'object') return v;
      if (v instanceof Date) return { [TAG]: 'date', v: v.getTime() };
      if (v instanceof ArrayBuffer) return { [TAG]: 'buffer', at: bytes(new Uint8Array(v)), n: v.byteLength };
      if (ArrayBuffer.isView(v)) {
        const name = ARRAYS.includes(v.constructor.name) ? v.constructor.name : 'Uint8Array';   // Node's Buffer arrives as a Uint8Array
        return { [TAG]: 'array', t: name, at: bytes(new Uint8Array(v.buffer, v.byteOffset, v.byteLength)), n: v.byteLength };
      }
      if (seen.has(v)) throw new Error('A message holds itself.');
      seen.add(v);
      let out;
      if (Array.isArray(v)) out = Array.from(v, walk);
      else if (v instanceof Map) out = { [TAG]: 'map', v: [...v].map(([k, x]) => [walk(k), walk(x)]) };
      else if (v instanceof Set) out = { [TAG]: 'set', v: [...v].map(walk) };
      else if (v instanceof Error) out = { [TAG]: 'error', name: v.name, message: v.message };
      else {
        out = {};
        for (const key of Object.keys(v)) if (v[key] !== undefined) out[key] = walk(v[key]);
        if (TAG in v) out = { [TAG]: 'object', v: out };
      }
      seen.delete(v);
      return out;
    }
    const json = new TextEncoder().encode(JSON.stringify(walk(value)));
    const start = (4 + json.length + 7) & ~7;
    const all = new Uint8Array(start + size);
    new DataView(all.buffer).setUint32(0, json.length, true);
    all.set(json, 4);
    for (const { at, piece } of pieces) all.set(piece, start + at);
    return all;
  }

  function decode(all, text) {
    const view = all instanceof ArrayBuffer ? new Uint8Array(all) : all;
    const length = new DataView(view.buffer, view.byteOffset, view.byteLength).getUint32(0, true);
    const start = (4 + length + 7) & ~7;
    const cut = (at, n) => view.slice(start + at, start + at + n);
    function walk(v) {
      if (typeof v === 'string') return text ? text(v) : v;
      if (v === null || typeof v !== 'object') return v;
      if (Array.isArray(v)) return v.map(walk);
      switch (v[TAG]) {
        case undefined: break;
        case 'undefined': return undefined;
        case 'number': return Number(v.v);
        case 'bigint': return BigInt(v.v);
        case 'date': return new Date(v.v);
        case 'buffer': return exact(cut(v.at, v.n));
        case 'array': { const Type = TYPES[v.t]; const own = exact(cut(v.at, v.n)); return new Type(own); }
        case 'map': return new Map(v.v.map(([k, x]) => [walk(k), walk(x)]));
        case 'set': return new Set(v.v.map(walk));
        case 'error': { const e = new Error(v.message); e.name = v.name; return e; }
        case 'object': v = v.v; break;
      }
      const out = {};
      for (const key of Object.keys(v)) out[key] = walk(v[key]);
      return out;
    }
    return walk(JSON.parse(new TextDecoder().decode(view.subarray(4, 4 + length))));
  }
  // (Buffer.slice shares its memory, so copy)
  function exact(piece) { const own = new Uint8Array(piece.byteLength); own.set(piece); return own.buffer; }

  return { encode, decode };
});
