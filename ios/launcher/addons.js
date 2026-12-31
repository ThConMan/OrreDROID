'use strict';
// Texture packs and fan translations brought from a zip, listed and removed: a phone's apps don't open each other's
// folders. The launcher and the game read them from the same folders as ever.
const fs = require('node:fs'), path = require('node:path');
const zip = require('./zip');
const stop = message => new Error(message);
const LARGEST = 256 << 20, MOST = 6 * 2 ** 30;
const TEXTURE = /^tex1_[^/\\]*\.(dds|png)$/i, CODE = /^[a-z0-9][a-z0-9_-]{0,31}$/i;   // (port.js, language-packs.js)

const partsOf = name => name.replace(/\\/g, '/').split('/').filter(part => part && part !== '.');
const files = entries => entries.map(entry => ({ entry, parts: partsOf(entry.name) }))
  .filter(({ entry, parts }) => parts.length && !/[\\/]$/.test(entry.name) && !parts.some(part => part === '..' || part === '__MACOSX' || part.startsWith('.')));
const plain = name => String(name).normalize('NFKD').replace(/[^\w. -]/g, '').replace(/^[. ]+|[. ]+$/g, '').slice(0, 80);

// Textures: every one in the zip, in a folder of the zip's name, under the folders it had
function textures(entries, called) {
  const top = plain(called) || 'Textures', taken = new Set();
  return files(entries).filter(({ parts }) => TEXTURE.test(parts.at(-1))).map(({ entry, parts }) => {
    const to = [...parts.slice(0, -1).map((part, i) => plain(part) || `folder-${i + 1}`), parts.at(-1)];
    const key = to.join('/').toLowerCase();
    if (taken.has(key)) return null;
    taken.add(key);
    return { entry, folder: top, to };
  }).filter(Boolean);
}
// Translations: each folder with a pack.json and a text.txt, by its own name or the zip's
function languages(entries, called) {
  const all = files(entries), out = [];
  for (const { parts } of all.filter(each => each.parts.at(-1).toLowerCase() === 'pack.json')) {
    const above = parts.slice(0, -1), inside = all.filter(each => each.parts.length > above.length && above.every((part, i) => each.parts[i] === part));
    if (!inside.some(each => each.parts.length === above.length + 1 && each.parts.at(-1).toLowerCase() === 'text.txt')) continue;
    const folder = plain(above.at(-1) ?? called).replace(/[ .]+/g, '-').replace(/^[^a-z0-9]+/i, '').slice(0, 32);
    if (!CODE.test(folder) || out.some(each => each.folder === folder)) throw stop("That translation's folder has a name that can't be used here.");
    for (const each of inside) {
      const to = each.parts.slice(above.length).map((part, i, list) => i === list.length - 1 && list.length === 1 && /^(pack\.json|text\.txt)$/i.test(part) ? part.toLowerCase() : plain(part));
      if (to.every(Boolean)) out.push({ entry: each.entry, folder, to });
    }
  }
  return out;
}

const KINDS = {
  textures: { title: 'Choose a texture pack, as a zip file', name: 'Texture pack', what: "texture pack's zip", plan: textures, none: "There are no textures in that zip. A pack made for Dolphin has files whose names start with tex1_." },
  languages: { title: 'Choose a translation, as a zip file', name: 'Translation', what: "translation's zip", plan: languages, none: "There's no translation in that zip. One is a folder with a pack.json and a text.txt in it." }
};
const list = root => (fs.existsSync(root) ? fs.readdirSync(root, { withFileTypes: true }) : []).filter(each => each.isDirectory() && !each.name.startsWith('.')).map(each => each.name).sort();

// Unpacks beside the others and moves into place once whole. `root(files, fd)` says where these go
async function bring(kind, file, root, replace, beside = path.dirname(file)) {
  const { plan, what, none } = KINDS[kind], fd = fs.openSync(file, 'r');
  let work = null;
  try {
    const wanted = plan(zip.entries(fd, what), path.parse(file).name);
    if (!wanted.length) throw stop(none);
    if (wanted.some(({ entry }) => entry.size > LARGEST || entry.packed > LARGEST) || wanted.reduce((sum, { entry }) => sum + entry.size, 0) > MOST) throw stop('That zip is too big.');
    work = path.join(beside, `.orre-${kind}`);
    fs.rmSync(work, { recursive: true, force: true });
    for (const { entry, folder, to } of wanted) {
      const target = path.join(work, folder, ...to);
      fs.mkdirSync(path.dirname(target), { recursive: true });
      try { await zip.unpack(fd, entry, target, what); }
      catch (error) { throw error.code === 'ENOSPC' ? stop("There isn't enough free space for that.") : error.said ? error : stop(`The ${what} is damaged, or has a password.`); }
    }
    const names = [...new Set(wanted.map(each => each.folder))], places = new Map(names.map(name => [name, root(path.join(work, name))]));
    const over = names.filter(name => fs.existsSync(path.join(places.get(name), name)));
    if (over.length && !await replace(over)) return null;
    for (const name of names) {
      const at = path.join(places.get(name), name), old = path.join(work, `.old-${name}`);
      fs.mkdirSync(places.get(name), { recursive: true });
      const had = fs.existsSync(at);
      if (had) fs.renameSync(at, old);
      try { fs.renameSync(path.join(work, name), at); } catch (error) { if (had) fs.renameSync(old, at); throw error; }
    }
    return { names, count: wanted.length };
  } finally {
    fs.closeSync(fd);
    if (work) fs.rmSync(work, { recursive: true, force: true });
  }
}

// The page's side (page.js). `roots`: textures, and a game's translations each
function setup({ electron, files: shared, roots, android }) {
  const { ipcMain, dialog } = electron;
  const places = { textures: [roots.textures], languages: [roots.languages, roots.languagesXd] };
  const all = kind => places[kind].flatMap((root, i) => list(root).map(name => ({ id: `${i}/${name}`, name })));
  const known = kind => { if (!Object.hasOwn(KINDS, kind)) throw stop('There is nothing of that kind here.'); return kind; };
  let busy = false;
  const alone = act => async (_event, ...args) => {
    if (busy) throw stop('Another file is on its way in already.');
    busy = true;
    try { return await act(...args); } finally { busy = false; }
  };
  const rootOf = kind => folder => {
    if (kind === 'textures') return roots.textures;
    let game = '';
    try { game = JSON.parse(fs.readFileSync(path.join(folder, 'pack.json'), 'utf8').replace(/^\uFEFF/, '')).game; } catch (_) { throw stop("That translation's pack.json can't be read."); }
    return game === 'GXXE01' ? roots.languagesXd : roots.languages;
  };
  ipcMain.handle('orre:addons', (_event, kind) => all(known(kind)));
  ipcMain.handle('orre:addon-bring', alone(async kind => {
    const { title, name } = KINDS[known(kind)];
    const { filePaths } = await dialog.showOpenDialog({ title, filters: [{ name, extensions: ['zip'] }] });
    if (!filePaths.length) return null;
    const copied = path.dirname(filePaths[0]) === path.join(shared, 'Imported');
    let brought;
    try { brought = await bring(kind, filePaths[0], rootOf(kind), async names => (await dialog.showMessageBox({ title: 'Replace it?', message: `You already have ${names.join(' and ')}.`,
      detail: 'The new one takes its place.', buttons: ['Cancel', 'Replace'], defaultId: 1, cancelId: 0 })).response === 1, shared); }
    finally { if (copied && (android || brought)) fs.rmSync(filePaths[0], { force: true }); }
    return brought;
  }));
  ipcMain.handle('orre:addon-remove', alone((kind, id) => {
    const one = all(known(kind)).find(each => each.id === id);
    if (!one) throw stop("That isn't there now.");
    fs.rmSync(path.join(places[kind][Number(id.split('/')[0])], one.name), { recursive: true, force: true });
    return all(kind);
  }));
}
module.exports = { textures, languages, bring, list, setup };
