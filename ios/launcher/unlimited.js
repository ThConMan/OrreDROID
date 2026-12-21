'use strict';
// "Unlimited" among the launcher's frame rates, as the game's own Settings screen has it (host/settings.c; COLO_FPS past 120)
const fs = require('node:fs'), path = require('node:path');
const FPS = 480;
const CHANGES = {
  'port.js': ["frameRate: [30, 60, 120].includes(", `frameRate: [30, 60, 120, ${FPS}].includes(`],
  'game-settings.js': ["'120 fps': 120 }", `'120 fps': 120, Unlimited: ${FPS} }`]
};
// A launcher with other words in these files is left as it is: it has no "Unlimited" then
const known = src => Object.entries(CHANGES).every(([name, [from]]) => fs.readFileSync(path.join(src, name), 'utf8').split(from).length === 2);

function teach(Module, src) {
  const folder = path.resolve(src);
  if (!known(folder)) return;
  const read = Module._extensions['.js'];
  Module._extensions['.js'] = (module, file) => {
    const change = path.dirname(path.resolve(file)) === folder && CHANGES[path.basename(file)];
    if (!change) return read(module, file);
    module._compile(fs.readFileSync(file, 'utf8').replace(change[0], () => change[1]), file);
  };
}
// index.html with it as the last choice
const OPTION = '<option value="120">120 fps (optional)</option>';
const page = (html, src) => known(src) ? html.replace(OPTION, () => `${OPTION}<option value="${FPS}">Unlimited (runs hot)</option>`) : html;
module.exports = { teach, page, known, FPS };
