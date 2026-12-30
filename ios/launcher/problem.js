'use strict';
// Sends a problem report to the developer's server, which keeps it for 90 days (report-server/ in the notes repo).
// The saved text file is still there for when it can't be reached.
const zlib = require('node:zlib');
const SERVER = process.env.ORRE_REPORTS || 'https://reports.digitalpond.space';

// what the player wrote, above the report itself
const whole = ({ said, who }, text) => `What went wrong: ${said}\nFrom: ${who || '(no name)'}\n\n${text}`;

function send({ app, version, said, who, text, files }) {
  const device = text.match(/^== (?:phone|iPhone) ==\r?\n(.+)$/m)?.[1].trim() || '';
  const about = Buffer.from(JSON.stringify({ app, version, device: device.slice(0, 80), who: who.slice(0, 40), said: said.slice(0, 1000), files, talk: true })).toString('base64');
  const body = zlib.gzipSync(whole({ said, who }, text));
  return post('/report', body, { 'Content-Type': 'application/gzip', 'X-Orre-About': about, 'User-Agent': app }, ({ id, key }) => id && { id, key }, {
    429: 'Too many reports at once. Wait a minute and try again.', else: "The report server isn't taking reports right now." });
}

// A picture or clip for the report just sent
function sendFile({ app, id, key, bytes }) {
  return post(`/file/${id}`, Buffer.from(bytes.buffer, bytes.byteOffset, bytes.byteLength), { 'Content-Type': 'application/octet-stream', 'X-Orre-Key': key || '', 'User-Agent': app }, ({ number }) => number, {
    413: 'It is over 20 MB.', 415: "It isn't a picture or video the server takes.", 429: 'Too many at once. Wait a minute.', else: 'There is no room for more pictures and clips today.' });
}

// Messages about reports sent before (talks.js)
const JSON_TOO = { 'Content-Type': 'application/json', 'User-Agent': 'Orre' };
const ask = reports => post('/talks', Buffer.from(JSON.stringify(reports)), JSON_TOO, answer => Array.isArray(answer) && answer, { else: 'No news could be had.' });
const say = (id, key, text) => post(`/talk/${id}`, Buffer.from(JSON.stringify({ text })), { ...JSON_TOO, 'X-Orre-Key': key }, ({ ok }) => ok, {
  404: 'That report was deleted.', 429: 'Too many messages at once. Wait a minute and try again.', 503: 'That is all the messages for today. Try tomorrow.', else: "The server isn't taking messages right now." });
// An open conversation: what is new after a message, and whether the developer is typing
const live = (id, key, asked) => post(`/live/${id}`, Buffer.from(JSON.stringify(asked)), { ...JSON_TOO, 'X-Orre-Key': key }, now => now.status && now, { else: 'No news could be had.' });

function post(where, body, headers, wanted, wrong) {
  const url = new URL(where, SERVER);
  return new Promise((resolve, reject) => {
    const unreachable = () => reject(new Error("It didn't go through. Check your internet and try again."));
    const request = require(url.protocol === 'http:' ? 'node:http' : 'node:https').request(url, { method: 'POST', timeout: 30000,
      headers: { ...headers, 'Content-Length': body.length } }, response => {
      let answer = '';
      response.setEncoding('utf8');
      response.on('data', part => { if (answer.length < 5e6) answer += part; });
      response.on('error', unreachable);
      response.on('end', () => {
        try {
          const found = [200, 201].includes(response.statusCode) && wanted(JSON.parse(answer));
          if (found) return resolve(found);
        } catch (_) { /* not the server's own answer */ }
        reject(Object.assign(new Error(wrong[response.statusCode] || wrong.else), { status: response.statusCode }));
      });
    });
    request.on('timeout', () => request.destroy(new Error('timeout')));
    request.on('error', unreachable);
    request.end(body);
  });
}

module.exports = { send, sendFile, ask, say, live };
