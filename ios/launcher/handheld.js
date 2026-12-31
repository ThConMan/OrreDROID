'use strict';
// The launcher's pages by touch, and by buttons alone (an AYN Thor), where they were made for a mouse. After page.js,
// whose pieces it uses (OrrePage); the same in both apps
(() => {
  const { make, sheet, whenBody, ipcRenderer, android } = window.OrrePage;
  const by = id => document.getElementById(id);
  const plain = error => String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '');
  const failed = error => sheet("That didn't work", [make('p', { textContent: plain(error) })], [{ text: 'OK', main: true, act() {} }], () => {});

  whenBody(() => {
    // Texture packs and translations, brought as a zip and removed here (addons.js)
    for (const [id, kind, one, after] of [
      ['open-custom-textures', 'textures', 'texture pack', 'You see them the next time you start the game.'],
      ['open-languages', 'languages', 'translation', "Pick it under Language, at the top of this list."]]) {
      const open = by(id), row = open?.closest('.field');
      if (!row) continue;
      row.classList.add('orre-many');
      const add = make('button', { type: 'button', className: 'subtle', textContent: 'Import' }), remove = make('button', { type: 'button', className: 'subtle', textContent: 'Remove', hidden: true });
      const buttons = make('div', { className: 'orre-row-buttons' }, add, remove);
      open.before(buttons);
      if (android) open.remove(); else buttons.append(open);
      const show = have => { remove.hidden = !have.length; };
      const look = () => ipcRenderer.invoke('orre:addons', kind).then(show, () => {});
      const again = () => { if (kind === 'languages') location.reload(); };   // (the launcher lists them as it opens)
      add.onclick = async () => {
        add.disabled = true;
        try {
          const brought = await ipcRenderer.invoke('orre:addon-bring', kind);
          if (brought) sheet(`${brought.names.join(' and ')} ${brought.names.length === 1 ? 'is' : 'are'} in`, [make('p', { textContent: kind === 'textures' ? `${brought.count} textures. ${after}` : after })], [{ text: 'OK', main: true, act: again }], again);
        } catch (error) { failed(error); } finally { add.disabled = false; look(); }
      };
      remove.onclick = async () => {
        const have = await ipcRenderer.invoke('orre:addons', kind).catch(() => []);
        let chosen = null;
        chosen = sheet(`Remove which ${one}?`, [make('div', { className: 'orre-files' }, ...have.map(each => make('button', { type: 'button', className: 'orre-file', textContent: each.name, onclick: () => chosen.close(() =>
          sheet(`Remove ${each.name}?`, [make('p', { textContent: `The ${one} goes from this app. To have it back, import its zip again.` })],
            [{ text: 'Cancel', act() {} }, { text: 'Remove', main: true, act: () => ipcRenderer.invoke('orre:addon-remove', kind, each.id).then(left => { show(left); again(); }, failed) }], () => {})) })))],
          [{ text: 'Cancel', act() {} }], () => {});
      };
      look();
    }

    // A party's order: two buttons under it for the Pokémon that is open, in place of dragging. (The launcher moves one
    // with Alt and an arrow key, which these press)
    const slots = by('party-slots');
    if (slots) {
      const move = key => () => {
        slots.querySelector('.tb-slot.selected')?.dispatchEvent(new KeyboardEvent('keydown', { key, altKey: true, bubbles: true, cancelable: true }));
        look();
        const pressed = key === 'ArrowUp' ? up : down;
        (pressed.disabled ? (pressed === up ? down : up) : pressed).focus({ preventScroll: true });   // (to press it again)
      };
      const up = make('button', { type: 'button', className: 'subtle', textContent: 'Move up', onclick: move('ArrowUp') }), down = make('button', { type: 'button', className: 'subtle', textContent: 'Move down', onclick: move('ArrowDown') });
      const both = make('div', { className: 'orre-order', hidden: true }, up, down);
      slots.after(both);
      const look = () => {
        const filled = [...slots.querySelectorAll('.tb-slot.filled')], at = filled.findIndex(each => each.classList.contains('selected'));
        both.hidden = filled.length < 2 || at < 0;
        up.disabled = at <= 0;
        down.disabled = at === filled.length - 1;
      };
      // The launcher makes the slots anew at each press, and a controller on one would lose its place
      let inSlots = false;
      by('party-editor').addEventListener('focusin', event => { inSlots = slots.contains(event.target); });
      new MutationObserver(() => {
        const pressed = document.activeElement;
        look();
        if (inSlots && (!pressed || pressed === document.body || pressed === by('party-editor'))) slots.querySelector('.tb-slot.selected')?.focus({ preventScroll: true });
        if (pressed?.disabled) (pressed === up ? down : up).focus({ preventScroll: true });   // (a controller stays by them)
      }).observe(slots, { childList: true });
      look();
    }
    // A move's handle moves it up one, at a press
    addEventListener('click', event => {
      const grip = event.target.closest?.('.tb-move-grip');
      if (grip) grip.dispatchEvent(new KeyboardEvent('keydown', { key: 'ArrowUp', altKey: true, bubbles: true, cancelable: true }));
    });

    // What a controller's buttons do here, for a moment when one takes over
    const hint = make('div', { className: 'orre-pad-hint' });
    for (const [key, does] of [['A', 'Select'], ['B', 'Back'], ['L R', 'Pages'], ['START', 'Settings']]) hint.append(make('kbd', { textContent: key }), make('span', { textContent: does }));
    hint.setAttribute('aria-hidden', 'true');
    document.body.append(hint);
    let on = false, away = 0;
    new MutationObserver(() => {
      const now = document.body.classList.contains('gamepad-active');
      if (now === on) return;
      on = now;
      clearTimeout(away);
      hint.classList.toggle('shown', on);
      if (on) away = setTimeout(() => hint.classList.remove('shown'), 7000);
    }).observe(document.body, { attributes: true, attributeFilter: ['class'] });
  });
})();
