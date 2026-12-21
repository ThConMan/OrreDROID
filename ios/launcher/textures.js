'use strict';
// scripts/install-textures.py in JavaScript, as a phone has no Python: downloads the pinned HD texture packs, checks
// them and unpacks them, printing the same lines (the launcher shows its progress from those). The same arguments.
const fs = require('node:fs'), path = require('node:path'), crypto = require('node:crypto');
const { pipeline } = require('node:stream/promises');
const { fetch } = require('./net');
const { entries, unpack } = require('./zip');

const stop = message => Object.assign(new Error(message), { said: true });
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));

async function download(say, url, part, size, before, total) {
  for (let attempt = 1; attempt <= 5; attempt++) {
    let have = fs.existsSync(part) ? fs.statSync(part).size : 0;
    if (have >= size) return;
    try {
      const response = await fetch(url, { headers: { 'User-Agent': 'colosseum-launcher', 'Accept-Encoding': 'identity', ...(have ? { Range: `bytes=${have}-` } : {}) } });
      if (response.status === 416) fs.rmSync(part, { force: true });   // what is there is not the start of this file
      if (!response.ok) {
        response.body?.resume();
        if (response.status < 500 && response.status !== 416) throw stop(`The HD texture download returned HTTP ${response.status}.`);
        throw new Error(`HTTP ${response.status}`);
      }
      if (have && response.status !== 206) have = 0;   // the server sent the whole file
      let last = 0;
      response.body.on('data', chunk => {
        have += chunk.length;
        if (Date.now() - last > 500) { last = Date.now(); say(`Texture download: ${before + have}/${total} bytes`); }
      });
      await pipeline(response.body, fs.createWriteStream(part, { flags: have ? 'a' : 'w' }));
      say(`Texture download: ${before + have}/${total} bytes`);
      if (have >= size) return;
    } catch (error) {
      if (error.said) throw error;
      say(`The HD texture download stopped (${error.cause?.message || error.message}). Trying again.`);
    }
    await wait(attempt * 3000);
  }
  throw stop('The HD texture download kept stopping. Check your connection and try again: it continues where it stopped.');
}

async function main(args, say) {
  args = [...args];
  let patch = null;
  const flag = args.indexOf('--patch');
  if (flag >= 0) { patch = { url: args[flag + 1], sha256: args[flag + 2], size: Number(args[flag + 3]) }; args.splice(flag, 4); }
  const [textures, url, sha256, size, folder, ...extra] = args;
  let parts = [{ url, sha256, size: Number(size) }];
  for (let i = 0; i < extra.length; i += 3) parts.push({ url: extra[i], sha256: extra[i + 1], size: Number(extra[i + 2]) });
  const target = path.join(textures, folder), marker = path.join(target, '.release');
  let have = {};
  try { have = JSON.parse(fs.readFileSync(marker, 'utf8')); } catch (_) { /* not set up */ }
  if (patch && have.sha256 === sha256) parts = [];   // the pack is there: only the patch is fetched
  const every = patch ? [...parts, patch] : parts, total = every.reduce((sum, each) => sum + each.size, 0);
  fs.mkdirSync(textures, { recursive: true });
  const files = every.map(each => path.join(textures, `pack-${each.sha256.slice(0, 12)}.zip.part`));
  for (const name of fs.readdirSync(textures))
    if (/^pack-.*\.zip\.part$/.test(name) && !files.includes(path.join(textures, name))) fs.rmSync(path.join(textures, name));
  say('Checking HD texture download');
  let before = 0;
  for (let i = 0; i < every.length; i++) { await download(say, every[i].url, files[i], every[i].size, before, total); before += every[i].size; }
  say('Checking the HD textures');
  for (let i = 0; i < every.length; i++) {
    const digest = crypto.createHash('sha256');
    for await (const chunk of fs.createReadStream(files[i], { highWaterMark: 1 << 20 })) digest.update(chunk);
    if (digest.digest('hex') !== every[i].sha256) { fs.rmSync(files[i]); throw stop('The HD texture download failed its SHA-256 check. Try again.'); }
  }
  if (parts.length) { fs.rmSync(target, { recursive: true, force: true }); fs.mkdirSync(target, { recursive: true }); }
  else fs.writeFileSync(marker, JSON.stringify({ sha256 }));   // names no patch until it is all in
  const prefix = `mods/textures/${folder}/`, jobs = [], open = [];
  for (const file of files) {
    const fd = fs.openSync(file, 'r');
    open.push(fd);
    for (const entry of entries(fd, 'HD texture pack')) if (entry.name.startsWith(prefix) && !entry.name.endsWith('/')) jobs.push({ fd, entry });
  }
  if (!jobs.length) throw stop('The HD texture pack holds no textures.');
  for (let i = 0; i < jobs.length; i++) {
    await unpack(jobs[i].fd, jobs[i].entry, path.join(target, path.posix.basename(jobs[i].entry.name)), 'HD texture pack');   // flat: no path leaves the folder
    if ((i + 1) % 100 === 0 || i + 1 === jobs.length) say(`Installing HD textures: ${i + 1}/${jobs.length}`);
  }
  for (const fd of open) fs.closeSync(fd);
  fs.writeFileSync(marker, JSON.stringify({ sha256, ...(patch ? { patch: patch.sha256 } : {}) }));
  for (const file of files) fs.rmSync(file);
  say(`Installed ${jobs.length} ${parts.length ? '' : 'fixed '}textures`);
}

module.exports = { main };
const { isMainThread, parentPort, workerData } = require('node:worker_threads');
if (!isMainThread && workerData?.installTextures)
  main(workerData.installTextures, text => parentPort.postMessage({ out: text + '\n' }))
    .then(() => parentPort.postMessage({ code: 0 }), error => { parentPort.postMessage({ err: (error.said ? error.message : error.stack) + '\n' }); parentPort.postMessage({ code: 1 }); });
