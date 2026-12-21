'use strict';
// fetch() and WebSocket for the launcher on a phone. Node's own fetch needs WebAssembly, which an iPhone app cannot
// have, and Node 18 has no WebSocket.
const http = require('node:http'), https = require('node:https'), fs = require('node:fs');
const { fileURLToPath } = require('node:url');
const zlib = require('node:zlib');

const TYPES = { png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', webp: 'image/webp' };

class HeaderList {
  constructor(from = {}) { this.map = new Map(); for (const [k, v] of from[Symbol.iterator] ? from : Object.entries(from)) this.set(k, Array.isArray(v) ? v.join(', ') : v); }
  get(name) { return this.map.get(String(name).toLowerCase()) ?? null; }
  has(name) { return this.map.has(String(name).toLowerCase()); }
  set(name, value) { this.map.set(String(name).toLowerCase(), String(value)); }
  entries() { return this.map.entries(); }
  forEach(each) { this.map.forEach((value, name) => each(value, name, this)); }
  [Symbol.iterator]() { return this.map.entries(); }
}

class Reply {
  constructor(body = null, { status = 200, statusText = '', headers = {}, url = '' } = {}) {
    this.status = status; this.statusText = statusText; this.url = url;
    this.headers = headers instanceof HeaderList ? headers : new HeaderList(headers);
    this.source = body;   // null, text, bytes or a stream
    this.bodyUsed = false;
  }
  get ok() { return this.status >= 200 && this.status < 300; }
  get body() { return this.source && typeof this.source.pipe === 'function' ? this.source : null; }
  async buffer() {
    if (this.bodyUsed) throw new TypeError('Body is unusable');
    this.bodyUsed = true;
    if (this.source === null || this.source === undefined) return Buffer.alloc(0);
    if (typeof this.source === 'string') return Buffer.from(this.source);
    if (typeof this.source.pipe !== 'function') return Buffer.from(this.source);
    const chunks = [];
    for await (const chunk of this.source) chunks.push(chunk);
    return Buffer.concat(chunks);
  }
  async arrayBuffer() { const b = await this.buffer(); return b.buffer.slice(b.byteOffset, b.byteOffset + b.length); }
  async text() { return (await this.buffer()).toString('utf8'); }
  async json() { return JSON.parse(await this.text()); }
}

function failed(message, cause) { const e = new TypeError(message); e.cause = cause; return e; }

async function fetch(input, options = {}) {
  let url = String(input?.url || input), hops = 0;
  if (url.startsWith('file:')) {
    const file = fileURLToPath(url);
    const bytes = await fs.promises.readFile(file);
    return new Reply(bytes, { headers: { 'content-type': TYPES[file.split('.').pop().toLowerCase()] || 'application/octet-stream' }, url });
  }
  let { method = 'GET', body = null } = options;
  const { signal } = options, headers = Object.fromEntries(new HeaderList(options.headers || {}));
  headers['accept-encoding'] ||= 'gzip, deflate, br';
  headers['user-agent'] ||= 'orre-launcher';
  if (typeof body === 'string') body = Buffer.from(body);
  else if (body && typeof body.entries === 'function' && !ArrayBuffer.isView(body)) throw new TypeError('Forms are not supported here.');
  for (;;) {
    const answer = await once(url, { method, body, headers, signal });
    const to = answer.headers.location;
    if (![301, 302, 303, 307, 308].includes(answer.statusCode) || !to || options.redirect === 'manual') {
      let stream = answer;
      const packed = answer.headers['content-encoding'];
      const unpack = { gzip: zlib.createGunzip, deflate: zlib.createInflate, br: zlib.createBrotliDecompress }[packed];
      const list = new HeaderList(answer.headers);
      if (unpack && method !== 'HEAD') {
        stream = answer.pipe(unpack());
        answer.on('error', error => stream.destroy(error));
        list.map.delete('content-encoding'); list.map.delete('content-length');
      }
      return new Reply(stream, { status: answer.statusCode, statusText: answer.statusMessage, headers: list, url });
    }
    answer.resume();
    if (++hops > 20) throw failed('fetch failed', new Error('redirect count exceeded'));
    const next = new URL(to, url);
    if (next.origin !== new URL(url).origin) delete headers.authorization;
    url = next.href;
    if (answer.statusCode === 303 || (answer.statusCode < 303 && method === 'POST')) { method = 'GET'; body = null; delete headers['content-type']; delete headers['content-length']; }
  }
}

function once(url, { method, body, headers, signal }) {
  return new Promise((resolve, reject) => {
    if (signal?.aborted) return reject(signal.reason);
    const client = url.startsWith('http:') ? http : https;
    const request = client.request(url, { method, headers: { ...headers, ...(body ? { 'content-length': body.length } : {}) } });
    const abort = () => { request.destroy(signal.reason instanceof Error ? signal.reason : new Error('aborted')); reject(signal.reason); };
    signal?.addEventListener('abort', abort, { once: true });
    request.on('response', answer => {
      answer.on('close', () => signal?.removeEventListener('abort', abort));
      resolve(answer);
    });
    request.on('error', error => reject(signal?.aborted ? signal.reason : failed('fetch failed', error)));
    request.end(body || undefined);
  });
}

module.exports = { fetch, Response: Reply, Headers: HeaderList };
