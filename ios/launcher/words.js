'use strict';
// Orre Launcher's own words where they speak of a computer: its keyboard, mouse, windows and folders. The page gets them
// as a phone or handheld has them. The files on disk stay the launcher's own; tools/words_test.js says when a new
// launcher has other words in one of these places (such a line then shows as the launcher wrote it).
const fs = require('node:fs'), path = require('node:path');

const CHANGES = android => {
  const here = android ? 'this device' : 'this phone', device = android ? 'device' : 'phone';
  return {
    'index.html': [
      ['Drag to change the order. The first one leads.', 'The first one leads.'],
      ['OpenGL may run better on this computer.', `OpenGL may run better on ${here}.`],
      // (Play before the launcher knows its games would leave it waiting for good; its first look at them turns it on)
      ['<button id="play" class="play">Continue</button>', '<button id="play" class="play" disabled>Getting ready…</button>'],
      ['Playing on the same computer? Just press <strong>START</strong> on Player 2\'s controller in the field.', 'Two controllers? Press <strong>START</strong> on Player 2\'s controller in the field.'],
      ['Your disc image stays on your computer.', `Your disc image stays on ${here}.`],
      ['or, on this computer', `or, on ${here}`],
      ['Copies your saves to the backup folder before and after', 'Copies your saves before and after'],
      ['Fast-forward is L + R together: both triggers, or both bumpers, on a controller, and Q + E or Tab on the keyboard. Hold runs', 'Fast-forward is L + R together, on the screen or on a controller (both triggers, or both bumpers). Hold runs'],
      ['A slower computer may not reach', `A slower ${device} may not reach`],
      ['>Open languages folder<', '>Open folder<'],
      ['With the keyboard and one controller, choose the controller: the keyboard is then player 1, menus included, and the controller player 2.', 'With one controller, choose the touch controls: they are then player 1, menus included, and the controller player 2.'],
      ['The controller (the keyboard is player 1)', 'The controller (the touch controls are player 1)'],
      ['>Open Pokémon packs folder<', '>Open folder<'],
      ['<div><dt>Build tools</dt>', '<div hidden><dt>Build tools</dt>'],
      ['As wide as the window', 'As wide as the screen'],
      ['stretch it to fill the window, or', 'stretch it to fill the screen, or'],
      ['are for 4K and larger screens and need a strong graphics card with plenty of memory, more so with anti-aliasing.', `are more than most ${device}s can keep up with.`],
      ['How the picture fits the window.', 'How the picture is made to fit the screen.'],
      ['so Picture sharpness is set aside while one is on. Sharpening sets how crisp they are. Both work on any graphics card.', 'so Resolution is set aside while one is on. Sharpening sets how crisp they are.'],
      ['Put texture packs made for Dolphin here: they replace', "Texture packs made for Dolphin, as a zip file: they replace"],
      ['>Open custom textures folder<', '>Open folder<'],
      ['data-binding-mode="keyboard" aria-pressed="true"', 'data-binding-mode="keyboard" aria-pressed="false"'],
      ['data-binding-mode="controller" aria-pressed="false"', 'data-binding-mode="controller" aria-pressed="true"'],
      ['Choose Change, then press a key. Esc cancels.', 'Choose Change, then press a button on your controller, or pick one from the list.'],
      ['Automatic follows the keyboard or controller you used last, and each shows the button or key you bound.', 'Automatic shows the touch buttons while you play by touch, and your controller\'s own while you use one.'],
      ['for Battle Mode. The keyboard is player 1.', 'for Battle Mode. The touch controls are player 1.'],
      ['L + R together, or Tab, speeds the game up', 'L + R together speeds the game up'],
      ['Controllers and keys', 'Controller buttons'],
      ['Drag to change the order. The first one leads.', 'The first one leads.'],
      ['The Pokémon\'s model. Drag or use the arrow keys to turn it, scroll to zoom.', 'The Pokémon\'s model. Drag to turn it.'],
      ['The hero\'s model. Drag or use the arrow keys to turn it, scroll to zoom.', 'The hero\'s model. Drag to turn it.'],
      ['Dark Settings, changelog and other windows in the launcher.', 'Dark Settings, changelog and other pages.']
    ],
    'renderer.js': [
      ['more.tabIndex = 0;', 'more.tabIndex = -1;'],   // (a controller stopped at More, and never came to the switch beside it)
      ["regions: '.switch, .field',", "regions: '.switch, .field:not(.orre-many)',"],
      ["let bindingMode = 'keyboard';", "let bindingMode = 'controller';"],
      ["$('rom-path').textContent = data.romError || config.rom ||", "$('rom-path').textContent = data.romError || config.rom?.split(/[\\\\/]/).pop() ||"],
      ["$('settings-rom-path').textContent = data.romError || config.rom ||", "$('settings-rom-path').textContent = data.romError || config.rom?.split(/[\\\\/]/).pop() ||"],
      ['Looking for saves on this computer…', `Looking for saves on ${here}…`],
      ['Found on this computer:', `Found on ${here}:`],
      ['or pick the button from the list. Esc cancels. \'', 'or pick the button from the list. \''],
      ['Press a button, or Esc to cancel.', 'Press a button, or pick Cancel in the list.'],
      ['or pick the button from the list. Esc cancels.\';\n    watchPad', 'or pick the button from the list.\';\n    watchPad'],
      ["option('', 'or choose…'), ", "option('', 'or choose…'), option('cancel', 'Cancel'), "],
      ['if (list.value) bindPad(list.value);', "if (list.value === 'cancel') stopCapture(); else if (list.value) bindPad(list.value);"],
      ["[['keyboard', 'Keyboard'], ", "[['gamecube', 'Touch controls'], "],
      ["['xbox', 'playstation', 'steamdeck', 'nintendo'] : [pad]", "['xbox', 'playstation', 'nintendo'] : [pad]"],
      ['then build a playable copy of the game on your computer.', `then get the game ready on ${here}.`],
      ["We'll build a playable copy of the game on your computer.", `We'll get the game ready on ${here}.`],
      ['`Drop your North American ${chosen.name} .gci save here, or the folder it is in, or choose it.', '`Choose your North American ${chosen.name} .gci save.'],
      ['`Saved games: ${data.saveDirectory}\\nBackups: ${data.backupDirectory}`', `'Backups of your saves stay on ${here}. Restore one below, or use Export to keep a save somewhere else.'`],
      ['in its languages folder shows in this list.', 'shows in this list once you import it.'],
      ['A fan translation is a folder with a pack.json and a text.txt: put it in the languages folder and it shows in the list above.', 'Import a fan translation as a zip file and it shows in the list above.'],
      ["A fan translation is a folder with a pack.json and a text.txt, made for ${game}: each game has its own languages folder, and a pack for one doesn't fit the other.", "Import a fan translation made for ${game} as a zip file. One made for the other game doesn't fit this one."],
      ['${item.name} (your folder)', '${item.name} (imported)'],
      ['They stay on this computer until you share one.', `They stay on ${here} until you share one.`],
      ['its report is saved in ${folder}.', 'its report is kept here.']
    ],
    'prompts.js': [
      [",\n    { id: 'steamdeck', label: 'Steam Deck' }, { id: 'nintendo', label: 'Nintendo Switch' },\n    { id: 'keyboard', label: 'PC keyboard' }\n", ",\n    { id: 'nintendo', label: 'Nintendo Switch' }\n"],
      [" { id: 'steamdeck', label: 'Steam Deck' },\n    { id: 'nintendo', label: 'Nintendo Switch' }, { id: 'gamecube'", "\n    { id: 'nintendo', label: 'Nintendo Switch' }, { id: 'gamecube'"]
    ],
    'online-page.js': [
      ['To share a replay, send its file: Show folder finds it, and Open replay adds one someone sent you. You can drop a replay file on this page too.', 'To share a replay, send its file with the button beside it. Open replay adds one someone sent you.']
    ],
    'team-builder.js': [
      ["textContent: '⠿', title: 'Drag onto another move to swap them (or Alt+↑ / Alt+↓)'", "textContent: '↑', title: 'Move up'"],
      ['`Move ${slot + 1}: drag or press Alt+Up or Alt+Down to reorder`', '`Move ${slot + 1}: move it up`']
    ]
  };
};

// A file's text as this phone shows it
function reword(name, text, android) {
  for (const [from, to] of CHANGES(android)[name] || []) text = text.replace(from, () => to);
  return text;
}
const has = name => Object.hasOwn(CHANGES(false), name);
// The places a launcher in `src` has other words in, or the same ones twice
const missing = src => Object.entries(CHANGES(false)).flatMap(([name, list]) => {
  const text = fs.readFileSync(path.join(src, name), 'utf8').replace(/\r\n/g, '\n');
  return list.filter(([from]) => text.split(from).length !== 2).map(([from]) => `${name}: ${text.split(from).length - 1}x ${from}`);
});
module.exports = { reword, has, missing };
