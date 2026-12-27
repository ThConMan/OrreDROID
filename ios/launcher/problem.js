'use strict';
// Sends a problem report to the developer's server, which keeps it for 90 days (report-server/ in the notes repo).
// The saved text file is still there for when it can't be reached.
const zlib = require('node:zlib');
const SERVER = process.env.ORRE_REPORTS || 'https://reports.digitalpond.space';

// what the player wrote, above the report itself
const whole = ({ said, who }, text) => `What went wrong: ${said}\nFrom: ${who || '(no name)'}\n\n${text}`;

function send({ app, version, said, who, text }) {
  const device = text.match(/^== (?:phone|iPhone) ==\r?\n(.+)$/m)?.[1].trim() || '';
  const about = Buffer.from(JSON.stringify({ app, version, device: device.slice(0, 80), who: who.slice(0, 40), said: said.slice(0, 1000) })).toString('base64');
  const body = zlib.gzipSync(whole({ said, who }, text));
  const url = new URL('/report', SERVER);
  return new Promise((resolve, reject) => {
    const unreachable = () => reject(new Error("The report didn't go through. Check your internet and try again."));
    const request = require(url.protocol === 'http:' ? 'node:http' : 'node:https').request(url, { method: 'POST', timeout: 30000,
      headers: { 'Content-Type': 'application/gzip', 'Content-Length': body.length, 'X-Orre-About': about, 'User-Agent': app } }, response => {
      let answer = '';
      response.setEncoding('utf8');
      response.on('data', part => { if (answer.length < 1e4) answer += part; });
      response.on('error', unreachable);
      response.on('end', () => {
        if (response.statusCode === 429) return reject(new Error('Too many reports at once. Wait a minute and try again.'));
        try {
          const { id } = JSON.parse(answer);
          if (response.statusCode === 201 && id) return resolve(id);
        } catch (_) { /* not the server's own answer */ }
        reject(new Error("The report server isn't taking reports right now."));
      });
    });
    request.on('timeout', () => request.destroy(new Error('timeout')));
    request.on('error', unreachable);
    request.end(body);
  });
}

module.exports = { send };
