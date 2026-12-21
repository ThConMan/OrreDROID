'use strict';
// Electron's nativeImage, for the few things the launcher asks of it: a picture's size and its pixels (BGRA, colours
// multiplied by alpha). Reads PNG and JPEG.
const fs = require('node:fs'), zlib = require('node:zlib');

function png(bytes) {
  if (bytes.length < 33 || bytes.readUInt32BE(0) !== 0x89504E47) return null;
  let width = 0, height = 0, depth = 0, kind = 0, lace = 0, palette = null, clear = null;
  const parts = [];
  for (let p = 8; p + 8 <= bytes.length;) {
    const n = bytes.readUInt32BE(p), type = bytes.toString('latin1', p + 4, p + 8), data = bytes.subarray(p + 8, p + 8 + n);
    if (type === 'IHDR') { width = data.readUInt32BE(0); height = data.readUInt32BE(4); depth = data[8]; kind = data[9]; lace = data[12]; }
    else if (type === 'PLTE') palette = data;
    else if (type === 'tRNS') clear = data;
    else if (type === 'IDAT') parts.push(data);
    else if (type === 'IEND') break;
    p += 12 + n;
  }
  const channels = { 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 }[kind];
  if (!width || !height || width * height > 1 << 26 || !channels || lace || ![1, 2, 4, 8, 16].includes(depth)) return null;
  const raw = zlib.inflateSync(Buffer.concat(parts)), bits = channels * depth, step = Math.max(1, bits >> 3), row = Math.ceil(width * bits / 8);
  if (raw.length < (row + 1) * height) return null;
  const out = new Uint8Array(width * height * 4);
  let before = new Uint8Array(row);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (row + 1)], line = raw.subarray(y * (row + 1) + 1, (y + 1) * (row + 1));
    for (let i = 0; i < row; i++) {
      const a = i >= step ? line[i - step] : 0, b = before[i], c = i >= step ? before[i - step] : 0;
      let add = 0;
      if (filter === 1) add = a;
      else if (filter === 2) add = b;
      else if (filter === 3) add = (a + b) >> 1;
      else if (filter === 4) { const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c); add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      line[i] = line[i] + add;
    }
    before = line;
    const sample = (x, channel) => {
      const i = x * channels + channel;
      if (depth === 8) return line[i];
      if (depth === 16) return line[i * 2];
      const value = (line[(i * depth) >> 3] >> (8 - depth - ((i * depth) & 7))) & ((1 << depth) - 1);
      return kind === 3 ? value : value * 255 / ((1 << depth) - 1);
    };
    for (let x = 0; x < width; x++) {
      const o = (y * width + x) * 4;
      let r, g, b, a = 255;
      if (kind === 3) { const i = sample(x, 0); r = palette[i * 3]; g = palette[i * 3 + 1]; b = palette[i * 3 + 2]; if (clear && i < clear.length) a = clear[i]; }
      else if (kind === 0 || kind === 4) { r = g = b = sample(x, 0); if (kind === 4) a = sample(x, 1); else if (clear && depth <= 8 && r === (depth === 8 ? clear[1] : clear[1] * 255 / ((1 << depth) - 1))) a = 0; }
      else { r = sample(x, 0); g = sample(x, 1); b = sample(x, 2); if (kind === 6) a = sample(x, 3); else if (clear && depth === 8 && r === clear[1] && g === clear[3] && b === clear[5]) a = 0; }
      out[o] = b * a / 255 + 0.5; out[o + 1] = g * a / 255 + 0.5; out[o + 2] = r * a / 255 + 0.5; out[o + 3] = a;
    }
  }
  return { width, height, data: out };
}

function jpeg(bytes) {
  if (bytes[0] !== 0xFF || bytes[1] !== 0xD8) return null;
  const { width, height, data } = require('jpeg-js').decode(bytes, { useTArray: true, formatAsRGBA: true, maxMemoryUsageInMB: 512 });
  for (let i = 0; i < data.length; i += 4) { const r = data[i]; data[i] = data[i + 2]; data[i + 2] = r; }
  return { width, height, data };
}

class Picture {
  constructor(picture) { this.picture = picture; }
  isEmpty() { return !this.picture; }
  getSize() { return this.picture ? { width: this.picture.width, height: this.picture.height } : { width: 0, height: 0 }; }
  toBitmap() { return this.picture ? Buffer.from(this.picture.data) : Buffer.alloc(0); }
  // each new pixel is the average of the old ones it covers
  resize({ width, height }) {
    const from = this.picture;
    if (!from) return this;
    width ||= Math.max(1, Math.round(from.width * height / from.height)); height ||= Math.max(1, Math.round(from.height * width / from.width));
    const data = new Uint8Array(width * height * 4);
    for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
      const x0 = Math.floor(x * from.width / width), x1 = Math.max(x0 + 1, Math.ceil((x + 1) * from.width / width));
      const y0 = Math.floor(y * from.height / height), y1 = Math.max(y0 + 1, Math.ceil((y + 1) * from.height / height));
      const sum = [0, 0, 0, 0];
      for (let v = y0; v < y1; v++) for (let u = x0; u < x1; u++) for (let c = 0; c < 4; c++) sum[c] += from.data[(v * from.width + u) * 4 + c];
      for (let c = 0; c < 4; c++) data[(y * width + x) * 4 + c] = sum[c] / ((x1 - x0) * (y1 - y0)) + 0.5;
    }
    return new Picture({ width, height, data });
  }
}
function read(bytes) { try { return new Picture(png(bytes) || jpeg(bytes)); } catch (_) { return new Picture(null); } }
module.exports = {
  createFromBuffer: bytes => read(Buffer.from(bytes)),
  createFromDataURL: url => read(Buffer.from(url.slice(url.indexOf(',') + 1), 'base64')),
  createFromPath: file => { try { return read(fs.readFileSync(file)); } catch (_) { return new Picture(null); } }
};
