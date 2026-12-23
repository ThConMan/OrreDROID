'use strict';
// What's new: this app's own releases, then the Orre Launcher releases it is made from, without what only a computer has.
// The app's come from whats-new.json on its GitHub page, so a note can be added or corrected there without an update;
// the copy in the app is for when that can't be reached.
const fs = require('node:fs'), path = require('node:path');
const NAME = process.env.ORRE_ANDROID === '1' ? 'OrreDROID' : 'OrreiOS', NOW = process.env.ORRE_APP_VERSION || '';
const FILE = 'whats-new.json', URL = `https://raw.githubusercontent.com/ThConMan/${NAME}/main/${FILE}`, PAGE = `https://github.com/ThConMan/${NAME}/releases`;
const COMPUTER = /\b(Windows|Mac|macOS|Linux|Steam|Intel|NVIDIA|AMD|GPU|Vulkan|OpenGL|DirectX|Metal|PC (?:needs|was|is)|your PC\b(?! box)|computer|graphics driver|compil\w*|builds?|build tools|antivirus|installer|Send logs|activity log|bug reports?|mouse|keyboard|keys?\b(?! items?)|F\d+|full ?screen|monitor|Discord|desktop|disc file|drive|Python|game window|its window|another window|update window)\b/;

function setup({ ipcMain, net, LAUNCHER, DATA, SRC, first }) {
  const notes = require(path.join(SRC, 'changelog.js')), seenFile = path.join(DATA, FILE);
  const read = file => { try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch (_) { return null; } };
  const ours = data => notes.normalize({ releases: (Array.isArray(data?.releases) ? data.releases : [])
    .map(each => ({ version: each?.version, date: each?.date, title: each?.title, launcher: each?.app, game: { changes: each?.games } })) });
  const orre = () => notes.normalize(read(path.join(LAUNCHER, notes.FILE))).releases.map(release => {
    const keep = lines => (lines || []).filter(line => !COMPUTER.test(line));
    return { ...release, version: `orre-${release.version}`, name: `Orre ${release.version}`, hotfixFor: null, launcher: keep(release.launcher), game: { version: null, commit: null, changes: keep(release.game?.changes) } };
  }).filter(release => release.launcher.length || release.game.changes.length);
  let latest = null;
  async function releases() {
    const inside = ours(read(path.join(__dirname, FILE)));
    if (!latest) try {
      const response = await net.fetch(URL, { cache: 'no-cache', signal: AbortSignal.timeout(6000) });
      if (!response.ok) throw new Error(`HTTP ${response.status}`);
      latest = notes.merge(ours(await response.json()), inside);
    } catch (error) { console.error(`What's new, the app's own copy: ${error.message}`); }
    return (latest || inside).releases;
  }
  const mark = () => { if (NOW) try { fs.writeFileSync(seenFile, JSON.stringify({ seen: NOW })); } catch (error) { console.error(`What's new: ${error.message}`); } };
  if (first) mark();   // a new install has nothing to catch up on
  const instead = {
    async changelog() {
      const all = await releases(), current = notes.baseVersion(NOW);
      return { current, beta: null, unseen: notes.unseen(all, { current: NOW, returning: true, seen: read(seenFile)?.seen }).map(each => each.version),
        releases: [...all.map(each => ({ ...each, from: NAME, title: current && notes.compareVersions(each.version, current) > 0 ? 'Not on this device yet' : each.title })), ...orre()] };
    },
    'changelog-seen': () => mark(),
    'open-changelog-page': () => require('./host').say({ url: PAGE })
  };
  // in place of main.js's own, as it registers them
  const handle = ipcMain.handle;
  ipcMain.handle = (channel, handler) => handle.call(ipcMain, channel, Object.hasOwn(instead, channel) ? instead[channel] : handler);
}
module.exports = { setup, COMPUTER };
