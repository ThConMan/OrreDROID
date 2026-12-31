// The launcher's pages in OrreiOS: what preload.js uses of Electron, and the questions its main program asks (a file,
// a name, yes or no), which Electron shows in windows of the system's. Loaded before the launcher's own scripts.
(() => {
  'use strict';
  // An older Android web view (Chrome before 114, as an AYN Thor's can be) has no popovers: the launcher's Play threw at
  // ':popover-open', and its menus and update card stood open. Here they are a class, with the parts the launcher uses.
  if (typeof HTMLElement === 'function' && !('showPopover' in HTMLElement.prototype)) {
    document.documentElement.classList.add('orre-no-popover');
    const OPEN = 'orre-popover-open', fix = selector => typeof selector === 'string' ? selector.replace(/:popover-open\b/g, `.${OPEN}`) : selector;
    for (const [proto, names] of [[Element.prototype, ['matches', 'closest', 'querySelector', 'querySelectorAll']], [Document.prototype, ['querySelector', 'querySelectorAll']], [DocumentFragment.prototype, ['querySelector', 'querySelectorAll']]])
      for (const name of names) {
        const was = proto[name];
        if (typeof was === 'function') proto[name] = function (selector, ...rest) { return was.call(this, fix(selector), ...rest); };
      }
    const kind = element => (element.getAttribute('popover') || 'auto').toLowerCase() === 'manual' ? 'manual' : 'auto';
    const isOpen = element => element.classList.contains(OPEN);
    const fire = (element, type, oldState, newState) => {
      const event = new Event(type, { cancelable: type === 'beforetoggle' });
      Object.assign(event, { oldState, newState });
      return element.dispatchEvent(event);
    };
    const hide = element => {
      if (!isOpen(element)) return;
      fire(element, 'beforetoggle', 'open', 'closed');
      element.classList.remove(OPEN);
      setTimeout(() => fire(element, 'toggle', 'open', 'closed'));
    };
    const show = element => {
      if (isOpen(element) || !fire(element, 'beforetoggle', 'closed', 'open')) return;
      if (kind(element) === 'auto') for (const other of document.querySelectorAll(`.${OPEN}`)) if (other !== element && kind(other) === 'auto' && !other.contains(element)) hide(other);
      element.classList.add(OPEN);
      setTimeout(() => fire(element, 'toggle', 'closed', 'open'));
    };
    Object.assign(HTMLElement.prototype, {
      showPopover() { show(this); },
      hidePopover() { hide(this); },
      togglePopover(force) { ((force === undefined ? !isOpen(this) : force) ? show : hide)(this); return isOpen(this); }
    });
    Object.defineProperty(HTMLElement.prototype, 'popover', { configurable: true,
      get() { return this.hasAttribute('popover') ? kind(this) : null; },
      set(value) { if (value == null) this.removeAttribute('popover'); else this.setAttribute('popover', value); } });
    // a button that names one opens it; a tap elsewhere, or Escape, closes the auto ones
    document.addEventListener('click', event => {
      const button = event.target.closest?.('[popovertarget]');
      const target = button && !button.disabled && document.getElementById(button.getAttribute('popovertarget'));
      if (target) {
        const action = button.getAttribute('popovertargetaction') || 'toggle';
        (action === 'show' || (action === 'toggle' && !isOpen(target)) ? show : hide)(target);
        return;
      }
      for (const open of [...document.querySelectorAll(`.${OPEN}`)]) if (kind(open) === 'auto' && !open.contains(event.target)) hide(open);
    }, true);
    document.addEventListener('keydown', event => {
      if (event.key !== 'Escape') return;
      const last = [...document.querySelectorAll(`.${OPEN}`)].filter(element => kind(element) === 'auto').pop();
      if (last) hide(last);
    }, true);
  }
  // (Chrome 105)
  if (typeof Element === 'function' && !Element.prototype.checkVisibility) {
    Element.prototype.checkVisibility = function (options = {}) {
      if (!this.isConnected || !this.getClientRects().length) return false;
      const style = getComputedStyle(this);
      return !((options.visibilityProperty || options.checkVisibilityCSS) && style.visibility !== 'visible') && !((options.opacityProperty || options.checkOpacity) && style.opacity === '0');
    };
  }
  const { encode, decode } = window.OrreCodec;
  const native = window.webkit?.messageHandlers?.orre;   // the app, when this is in it
  // Pictures the launcher names colo-texture://… come from this server
  const SCHEME = 'colo-texture://', HERE = '/scheme/colo-texture/';
  const inward = text => text.startsWith(SCHEME) ? HERE + text.slice(SCHEME.length) : text;
  const outward = text => text.startsWith(HERE) ? SCHEME + text.slice(HERE.length) : text;

  const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
  // The server is gone for a moment when the app comes back from the background. A request that never reached it is sent again.
  async function reach(url, options) {
    for (let attempt = 0; ; attempt++) {
      try { return await fetch(url, options); }
      catch (error) { if (attempt >= 20) throw error; await wait(150 + attempt * 50); }
    }
  }
  const listeners = new Map();
  const ipcRenderer = {
    async invoke(channel, ...args) {
      const response = await reach(`/ipc/${encodeURIComponent(channel)}`, { method: 'POST', body: encode(args, outward) });
      if (!response.ok) throw new Error(`The launcher didn't answer (${response.status}).`);
      const answer = decode(await response.arrayBuffer(), inward);
      if (answer.error) throw new Error(answer.error);
      return answer.ok;
    },
    on(channel, listener) { if (!listeners.has(channel)) listeners.set(channel, []); listeners.get(channel).push(listener); return ipcRenderer; },
    send(channel, ...args) { ipcRenderer.invoke(channel, ...args).catch(() => {}); }
  };
  window.OrreRequire = name => {
    if (name !== 'electron') throw new Error(`${name} is not here`);
    return { ipcRenderer, contextBridge: { exposeInMainWorld: (key, api) => { window[key] = api; } },
      webFrame: { getZoomFactor: () => 1 }, webUtils: { getPathForFile: () => '' } };
  };
  async function listen() {
    let last = null;
    for (;;) {
      try {
        const response = await fetch(last === null ? '/events' : `/events?after=${last}`, { cache: 'no-store' });
        if (!response.ok) throw new Error(String(response.status));
        const answer = decode(await response.arrayBuffer());
        last = answer.last;
        for (const message of answer.messages) {
          const [channel, ...args] = decode(message, inward);
          for (const listener of listeners.get(channel) || []) try { listener({}, ...args); } catch (error) { console.error(error); }
        }
      } catch (_) { await wait(400); }
    }
  }
  listen();

  // --- The questions
  const make = (tag, properties = {}, ...children) => {
    const element = Object.assign(document.createElement(tag), properties);
    element.append(...children.filter(Boolean));
    return element;
  };
  const sizeText = n => n >= 1e9 ? `${(n / 1e9).toFixed(2)} GB` : n >= 1e6 ? `${(n / 1e6).toFixed(1)} MB` : `${Math.max(1, Math.round(n / 1e3))} KB`;
  function sheet(title, content, buttons, cancelled) {
    const dialog = make('dialog', { className: 'orre-sheet' });
    const close = answer => { if (!dialog.isConnected) return; dialog.close(); dialog.remove(); answer?.(); };
    dialog.append(make('h2', { textContent: title }), make('div', { className: 'orre-sheet-body' }, ...content),
      make('div', { className: 'orre-sheet-buttons' }, ...buttons.map(({ text, act, main, stay }) =>
        make('button', { type: 'button', textContent: text, className: main ? 'primary' : 'secondary', onclick: () => stay ? act() : close(act) }))));
    dialog.addEventListener('cancel', event => {
      if (event.target !== dialog) return;   // a file picker in it was backed out of, which says so here too
      event.preventDefault();
      close(cancelled);
    });
    document.body.append(dialog);
    dialog.showModal();
    return { dialog, close };
  }
  // The keyboard covers the bottom of the page: a sheet stands on it, and what is typed in stays in sight. Where little
  // room is left (a phone on its side) all of the sheet scrolls, its title and buttons too. The iPhone app says how much
  // of its height the keyboard takes, and hears whether a sheet is open; Android makes the page smaller instead
  const LOW = 320;
  let keyboard = 0;
  const typedInView = () => { const at = document.activeElement; if (at?.closest?.('.orre-sheet') && at.matches('input, textarea')) at.scrollIntoView({ block: 'nearest' }); };
  const fitSheets = () => {
    const root = document.documentElement;
    root.style.setProperty('--keyboard', `${keyboard}px`);
    root.classList.toggle('orre-keyboard', keyboard > 0);
    root.classList.toggle('orre-low', root.clientHeight - keyboard < LOW);
    requestAnimationFrame(typedInView);
    setTimeout(typedInView, 300);   // (once it has moved there)
  };
  window.orreKeyboard = (covered, height) => {
    keyboard = Math.round(covered / height * document.documentElement.clientHeight) || 0;
    fitSheets();
    return keyboard > 0 && Boolean(document.querySelector('.orre-sheet[open]'));
  };
  addEventListener('resize', fitSheets);
  addEventListener('focusin', () => requestAnimationFrame(typedInView));
  // An Android web view once failed to open a picture it opened every time after: two ways, and again after a moment
  async function opened(file) {
    let wrong;
    for (const wait of [0, 300, 1200]) {
      if (wait) await new Promise(done => setTimeout(done, wait));
      const image = new Image(), link = URL.createObjectURL(file);
      try {
        image.src = link;
        await image.decode();
        return { picture: image, width: image.naturalWidth, height: image.naturalHeight };
      } catch (error) { wrong = error; } finally { URL.revokeObjectURL(link); }
      try {
        const bitmap = await createImageBitmap(file);
        return { picture: bitmap, width: bitmap.width, height: bitmap.height };
      } catch (error) { wrong = error; }
    }
    console.error('a picture for a report did not open', file.type, file.size, wrong);
    throw new Error("This phone can't open that picture.");
  }
  // A picture is sent as a JPEG of at most 2000 pixels a side, which also leaves out where it was taken. A clip goes as it is
  async function forReport(file) {
    if (!file.type.startsWith('image/')) return new Uint8Array(await file.arrayBuffer());
    const { picture, width, height } = await opened(file);
    const scale = Math.min(1, 2000 / Math.max(width, height));
    const canvas = make('canvas', { width: Math.max(1, Math.round(width * scale)), height: Math.max(1, Math.round(height * scale)) });
    canvas.getContext('2d').drawImage(picture, 0, 0, canvas.width, canvas.height);
    const small = await new Promise(done => canvas.toBlob(done, 'image/jpeg', 0.85));
    if (!small) throw new Error("This phone couldn't make that picture smaller.");
    return new Uint8Array(await small.arrayBuffer());
  }
  // A problem report: sent to the developer, or saved as a text file to send some other way
  // What was typed is kept until it is sent, however the sheet was closed, or the app
  const typed = {};
  const typedBefore = ipcRenderer.invoke('orre:typed').then(before => { for (const name in before) typed[name] ??= before[name]; }).catch(() => {});
  let saving = 0;
  const saveTyped = () => { clearTimeout(saving); saving = 0; ipcRenderer.invoke('orre:typed', typed).catch(() => {}); };
  document.addEventListener('visibilitychange', () => { if (saving && document.visibilityState === 'hidden') saveTyped(); });
  const keeping = (name, box) => {
    box.value = typed[name] || '';
    typedBefore.then(() => { box.value ||= typed[name] || ''; });
    box.addEventListener('input', () => { typed[name] = box.value; saving ||= setTimeout(saveTyped, 300); });
    return () => { typed[name] = box.value = ''; saveTyped(); };
  };
  let picked = [];   // (its pictures and clips, while the page is open)
  const problem = saveFile => {
    const said = make('textarea', { rows: 4, maxLength: 1000, placeholder: 'What went wrong, and what were you doing?' });
    const who = make('input', { type: 'text', maxLength: 40, placeholder: 'Your Discord name (optional)', autocapitalize: 'off', spellcheck: false });
    const about = "This sends what you write here, any pictures or clips you add, your device's details, the names of the files in the game folder, and the app and game logs with any crash reports to OrreiOS's developer. Your saves aren't sent. Reports are deleted after 90 days, pictures and clips after 14.";
    const note = make('p', { className: 'orre-note', textContent: about });
    const saidSent = keeping('report', said);
    keeping('who', who);
    let busy = false;
    const files = picked, MOST = 3, BIGGEST = 20 * 2 ** 20;
    const list = make('div', { className: 'orre-files' });
    const choose = make('input', { type: 'file', accept: 'image/*,video/*', multiple: true, hidden: true });
    const add = make('button', { type: 'button', className: 'orre-file', onclick: () => { if (!busy) choose.click(); } },
      make('span', { textContent: 'Add pictures or clips (optional)' }), make('small', { textContent: `Up to ${MOST}` }));
    const listed = () => {
      list.replaceChildren(...files.map(file => make('button', { type: 'button', className: 'orre-file', onclick: () => { if (busy) return; files.splice(files.indexOf(file), 1); listed(); } },
        make('span', { textContent: file.name || (file.type.startsWith('video/') ? 'Clip' : 'Picture') }), make('small', { textContent: 'Remove' }))), ...(files.length < MOST ? [add] : []));
    };
    choose.onchange = () => {
      const problems = [];
      for (const file of choose.files) {
        if (!/^(image|video)\//.test(file.type)) problems.push('Only pictures and videos can be added.');
        else if (file.type.startsWith('video/') && file.size > BIGGEST) problems.push(`That clip is ${Math.round(file.size / 2 ** 20)} MB. Clips can be up to 20 MB, so trim it first.`);
        else if (files.length >= MOST) problems.push(`Up to ${MOST} pictures or clips fit in a report.`);
        else files.push(file);
      }
      choose.value = '';
      note.textContent = problems[0] || about;
      listed();
    };
    listed();
    const shown = sheet('Report a problem', [said, who, list, choose, note], [{ text: 'Cancel', act() {} },
      { text: 'Save a file', act: saveFile },
      { text: 'Send', main: true, stay: true, async act() {
        if (busy) return;
        if (!said.value.trim()) { note.textContent = 'Say what went wrong first.'; said.focus(); return; }
        busy = true;
        note.textContent = 'Sending…';
        try {
          const { id, key } = await ipcRenderer.invoke('orre:report-send', { said: said.value.trim(), who: who.value.trim(), files: files.length });
          const missed = [];
          for (const [at, file] of files.entries()) {
            note.textContent = `Sending ${at + 1} of ${files.length} pictures or clips…`;
            try { await ipcRenderer.invoke('orre:report-file', { id, key, bytes: await forReport(file) }); }
            catch (error) { missed.push(`${file.name || `Number ${at + 1}`} wasn't sent: ${String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '')}`); }
          }
          saidSent();
          picked = [];
          ipcRenderer.invoke('orre:talks').then(gotReports).catch(() => {});
          shown.close(() => sheet('Report sent', [make('p', { textContent: `Thank you. Its code is ${id}.${key ? ' If the developer writes back, you will see it here, under Report.' : ''}` }), ...missed.map(textContent => make('p', { className: 'orre-note', textContent }))], [{ text: 'OK', main: true, act() {} }], () => {}));
        } catch (error) {
          note.textContent = String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '');
        } finally { busy = false; }
      } }], () => {});
  };
  // --- The reports sent from here, and what the developer and the player write to each other about them
  const why = error => String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '');
  const STATUS = { new: 'Received', working: 'Being looked at', waiting: 'Waiting for your answer', fixed: 'Fixed', closed: 'Closed' };
  let reports = [], news = null, talkOpen = null;
  const gotReports = list => {
    reports = Array.isArray(list) ? list : [];
    const fresh = reports.filter(each => each.news && each.id !== talkOpen?.id);
    document.querySelector('.orre-report-tab')?.classList.toggle('orre-news', fresh.length > 0);
    news?.remove();
    news = null;
    if (fresh.length && !document.querySelector('dialog[open]')) {
      const [first] = fresh, text = fresh.length > 1 ? `News about ${fresh.length} of your reports` : first.status === 'fixed' ? 'Your report was marked as fixed' : first.status === 'closed' ? 'Your report was closed' : 'The developer wrote to you about your report';
      news = make('button', { type: 'button', className: 'orre-news-note', textContent: text, onclick: () => fresh.length > 1 ? myReports() : talk(first.id) });
      document.body.append(news);
    }
    const now = talkOpen && reports.find(each => each.id === talkOpen.id);
    if (now) talkOpen.show(now);
  };
  // **Bold** and *italic* in a message, as Discord has them (report-server's pages.js has the same).
  // Made as elements around text, so nothing else in a message can be more than text
  const MARK = /\*\*(\S|\S[^]*?\S)\*\*(?!\*)|(^|[^\w*])\*([^\s*]|[^\s*][^*]*?[^\s*])\*(?!\w)/;
  const formatted = text => {
    const found = MARK.exec(text);
    if (!found) return [text];
    const [all, bold, before = '', italic] = found;
    return [text.slice(0, found.index) + before, make(bold ? 'b' : 'i', {}, ...formatted(bold ?? italic)), ...formatted(text.slice(found.index + all.length))];
  };
  const talk = id => {
    const said = make('div', { className: 'orre-talk' });
    said.setAttribute('role', 'log');
    const text = make('textarea', { rows: 2, maxLength: 1000, placeholder: 'Write to the developer' });
    const textSent = keeping(id, text);
    const ABOUT = "Only you and OrreiOS's developer can read this. Don't send passwords. It is deleted with the report, 90 days after you sent it.";
    const note = make('p', { className: 'orre-note', textContent: ABOUT });
    const typing = make('div', { className: 'orre-typing', hidden: true }, make('i', {}), make('i', {}), make('i', {}));
    typing.setAttribute('role', 'status');
    typing.setAttribute('aria-label', 'The developer is typing');
    const inView = () => (document.activeElement === text ? text : typing.hidden ? said.lastChild : typing)?.scrollIntoView({ block: 'nearest' });
    // While it is open it asks every few seconds what is new, and says whether the player is typing
    let typedAt = 0, busyAt = Date.now(), timer = 0, asking = false, again = false, closed = false;
    const typingNow = () => Boolean(text.value.trim()) && Date.now() - typedAt < 5000;
    const live = async () => {
      clearTimeout(timer);
      if (closed || document.visibilityState !== 'visible') return;   // (goes on when it is looked at again)
      if (asking) { again = true; return; }
      asking = true;
      let wait = 3000;
      try {
        const now = await ipcRenderer.invoke('orre:talk-live', id, typingNow());
        if (closed) return;
        if (typing.hidden === Boolean(now.typing)) { typing.hidden = !now.typing; if (now.typing) inView(); }
        if (now.typing || now.changed) busyAt = Date.now();
        if (now.list) gotReports(now.list);
        if (now.gone) { closed = true; note.textContent = 'This report was deleted.'; return; }
        if (Date.now() - Math.max(busyAt, typedAt) > 300000) wait = 15000;
      } catch (_) { wait = 10000; typing.hidden = true; } finally { asking = false; }
      if (again) { again = false; wait = 0; }
      timer = setTimeout(live, wait);
    };
    document.addEventListener('visibilitychange', live);
    text.addEventListener('input', () => {
      const before = typingNow();
      typedAt = Date.now();
      if (typingNow() !== before) live();
    });
    let count = -1, busy = false;
    const show = report => {
      status.textContent = `${STATUS[report.status] || report.status} · sent ${when(report.at)}`;
      if (report.messages.length === count) return;
      count = report.messages.length;
      said.replaceChildren(make('div', { className: 'orre-mine' }, make('small', { textContent: 'Your report' }), make('p', { textContent: report.said })),
        ...report.messages.map(({ ours, text, at }) => make('div', { className: ours ? 'orre-theirs' : 'orre-mine' }, make('small', { textContent: `${ours ? 'Developer' : 'You'} · ${when(at)}` }), make('p', {}, ...formatted(text)))));
      inView();
      ipcRenderer.invoke('orre:talk-read', id).then(gotReports).catch(() => {});
    };
    const status = make('p', { className: 'orre-note' });
    const over = () => { closed = true; clearTimeout(timer); document.removeEventListener('visibilitychange', live); talkOpen = null; ipcRenderer.invoke('orre:talk-read', id).then(gotReports).catch(() => {}); };
    sheet(`Report ${id}`, [status, said, typing, text, note], [{ text: 'Close', act: over }, { text: 'Send', main: true, stay: true, async act() {
      if (busy) return;
      if (!text.value.trim()) return text.focus();
      busy = true;
      note.textContent = 'Sending…';
      try {
        const list = await ipcRenderer.invoke('orre:talk-answer', id, text.value.trim());
        textSent();
        note.textContent = ABOUT;
        gotReports(list);
        live();
      } catch (error) { note.textContent = why(error); } finally { busy = false; }
    } }], over);
    const report = reports.find(each => each.id === id);
    talkOpen = { id, show };
    news?.remove();
    if (report) show(report);
    live();
  };
  let newReport = () => {};
  const myReports = () => {
    let shown;
    const rows = reports.map(each => {
      const row = make('button', { type: 'button', className: 'orre-file orre-choice', onclick: () => shown.close(() => talk(each.id)) },
        make('span', { textContent: each.said }), make('small', { textContent: `${each.news ? 'New · ' : ''}${STATUS[each.status] || each.status} · ${each.id} · ${when(each.at)}` }));
      if (each.news) row.classList.add('orre-unread');
      return row;
    });
    shown = sheet('Your reports', [make('div', { className: 'orre-files' }, ...rows)], [{ text: 'Close', act() {} }, { text: 'Report a problem', main: true, act: () => newReport() }], () => {});
    ipcRenderer.invoke('orre:talks', true).catch(() => {});
  };
  ipcRenderer.on('orre:talks', (_event, list) => gotReports(list));
  // Looked for once a minute, so that the dot comes by itself
  let looked = Date.now();
  const lookAgain = () => {
    if (document.visibilityState !== 'visible' || !reports.length || talkOpen || Date.now() - looked < 15000) return;
    looked = Date.now();
    ipcRenderer.invoke('orre:talks', true).catch(() => {});
  };
  document.addEventListener('visibilitychange', lookAgain);
  setInterval(lookAgain, 60000);

  const reply = (id, value) => reach('/answer', { method: 'POST', body: encode({ id, value }) });

  // the app picks and keeps a file itself; a browser sends it
  const pick = about => native.postMessage({ pick: about.extensions, many: Boolean(about.many) });
  function upload(file, progress) {
    return new Promise((resolve, reject) => {
      const send = new XMLHttpRequest();
      send.open('POST', `/upload/${encodeURIComponent(file.name)}`);
      send.upload.onprogress = event => progress(event.loaded / (event.total || file.size || 1));
      send.onload = () => send.status === 200 ? resolve(JSON.parse(send.responseText).path) : reject(new Error(send.responseText || 'The file could not be copied.'));
      send.onerror = () => reject(new Error('The file could not be copied. Keep OrreiOS open while it copies.'));
      send.send(file);
    });
  }
  const questions = {
    open(about) {
      const chosen = new Set(), done = value => reply(about.id, value);
      const list = make('div', { className: 'orre-files' });
      const note = make('p', { className: 'orre-note' });
      const buttons = [{ text: 'Cancel', act: () => done(null) }];
      let shown;
      for (const file of about.files) {
        const row = make('button', { type: 'button', className: 'orre-file' }, make('span', { textContent: file.name }), make('small', { textContent: file.folder ? 'Folder' : sizeText(file.size) }));
        row.onclick = () => {
          if (!about.many) return shown.close(() => done([file.path]));
          chosen.has(file.path) ? chosen.delete(file.path) : chosen.add(file.path);
          row.setAttribute('aria-pressed', String(chosen.has(file.path)));
        };
        list.append(row);
      }
      note.textContent = about.folders ? 'Folders in OrreiOS, in the Files app.' : about.files.length ? 'In OrreiOS already, or choose another from this device.' : 'Nothing suitable is in OrreiOS yet. Choose one from this device.';
      if (!about.folders) {
        const input = make('input', { type: 'file', multiple: about.many, hidden: true });
        input.onchange = async () => {
          const paths = [];
          try {
            for (const file of input.files) {
              if (about.extensions.length && !about.extensions.includes(file.name.split('.').pop().toLowerCase())) throw new Error(`${file.name} isn't the right kind of file (${about.extensions.map(each => '.' + each).join(', ')}).`);
              paths.push(await upload(file, part => { note.textContent = `Copying ${file.name}: ${Math.round(part * 100)}%`; }));
            }
            if (paths.length) shown.close(() => done(paths));
          } catch (error) { note.textContent = error.message; input.value = ''; }
        };
        list.append(input);
        buttons.push({ text: 'From this device…', stay: true, main: !about.files.length, act: async () => {
          if (!native) return input.click();
          note.textContent = 'Copying the file into OrreiOS…';
          const picked = await pick(about).catch(error => ({ error: error.message }));
          if (picked?.paths?.length) return shown.close(() => done(picked.paths));
          note.textContent = picked?.error || 'No file was chosen.';
        } });
      }
      if (about.many) buttons.push({ text: 'Choose', main: true, act: () => done(chosen.size ? [...chosen] : null) });
      shown = sheet(about.title, [note, list], buttons, () => done(null));
      if (!about.files.length) shown.dialog.querySelector('.primary')?.focus();   // (where a controller starts)
    },
    save(about) {
      const name = make('input', { type: 'text', value: about.name, spellcheck: false, autocapitalize: 'off' });
      const content = [make('p', { className: 'orre-note', textContent: about.android ? 'Android asks where to keep it next.' : 'Saved in the Files app, under OrreiOS, Exports.' }), name];
      if (about.kinds.length > 1) {
        const kind = make('select', {}, ...about.kinds.map(each => make('option', { value: each.extension, textContent: each.name })));
        kind.onchange = () => { name.value = `${name.value.replace(/\.[^.]+$/, '')}.${kind.value}`; };
        content.push(kind);
      }
      sheet(about.title, content, [{ text: 'Cancel', act: () => reply(about.id, null) }, { text: 'Save', main: true, act: () => reply(about.id, name.value) }], () => reply(about.id, null));
    },
    message(about) {
      const check = about.checkbox && make('input', { type: 'checkbox' });
      const answer = response => reply(about.id, { response, checked: Boolean(check?.checked) });
      sheet(about.message || about.title, [about.detail && make('p', { textContent: about.detail }), check && make('label', { className: 'orre-check' }, check, about.checkbox)],
        about.buttons.map((text, i) => ({ text, main: i === about.defaultId, act: () => answer(i) })), () => answer(about.cancelId));
    },
    async paste(about) {
      let text = '';
      try { text = native ? await native.postMessage({ paste: true }) : await navigator.clipboard.readText(); } catch (_) { /* nothing to paste */ }
      reply(about.id, text || '');
    }
  };
  const whenBody = act => document.body ? act() : addEventListener('DOMContentLoaded', act, { once: true });
  ipcRenderer.on('orre:ask', (_event, about) => whenBody(() => questions[about.kind](about)));
  ipcRenderer.on('orre:text', (_event, title, text) => whenBody(() => sheet(title, [make('pre', { textContent: text })], [{ text: 'Close', main: true, act() {} }], () => {})));
  window.OrrePage = { make, sheet, whenBody, ipcRenderer, android: true };   // (handheld.js)
  const root = document.documentElement;
  root.classList.add('orre-phone', 'orre-android');
  // Settings' "Text and UI size" (electron.js says the same for a page that opens with it)
  ipcRenderer.on('orre:zoom', (_event, zoom) => {
    document.querySelector('meta[name="viewport"]')?.setAttribute('content', zoom === 1 ? 'width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover'
      : `initial-scale=${zoom}, minimum-scale=${zoom}, maximum-scale=${zoom}, user-scalable=no, viewport-fit=cover`);
  });
  // which end of the screen the camera is at
  const turned = () => {
    root.classList.toggle('camera-left', window.orientation === 90);
    root.classList.toggle('camera-right', window.orientation === -90);
  };
  turned();
  addEventListener('orientationchange', turned);
  addEventListener('resize', turned);

  // A window's top pulled down puts it away, as its close button does
  let pulled = null;
  addEventListener('touchstart', event => {
    const head = event.target.closest?.('.launcher-modal > .modal-head'), close = head?.querySelector('.modal-close');
    pulled = close && event.touches.length === 1 && !event.target.closest('button') ? { sheet: head.parentElement, close, from: event.touches[0].clientY, by: 0, at: event.timeStamp } : null;
  }, { passive: true });
  addEventListener('touchmove', event => {
    if (!pulled) return;
    pulled.by = Math.max(0, event.touches[0].clientY - pulled.from);
    pulled.sheet.style.transition = 'none';
    pulled.sheet.style.transform = `translateY(${pulled.by}px)`;
  }, { passive: true });
  const letGo = event => {
    if (!pulled) return;
    const { sheet, close, by, at } = pulled, away = event.type === 'touchend' && (by > 110 || (by > 30 && by / (event.timeStamp - at) > 0.6));
    pulled = null;
    sheet.style.transition = 'transform .22s cubic-bezier(.2, .85, .25, 1)';
    sheet.style.transform = away ? 'translateY(100%)' : '';
    setTimeout(() => { if (away) close.click(); sheet.style.transition = sheet.style.transform = ''; }, away ? 200 : 230);
  };
  addEventListener('touchend', letGo);
  addEventListener('touchcancel', letGo);

  // A press is felt, as iOS's own controls are: a light tap for a button, a tick for a switch or a choice
  if (native) {
    const feel = kind => { native.postMessage({ feel: kind }).catch(() => {}); };
    addEventListener('click', event => { const on = event.target.closest?.('button, summary, [role="tab"]'); if (on && !on.disabled) feel(on.id === 'play' ? 'play' : 'tap'); }, true);
    addEventListener('change', event => { if (event.target.matches?.('input[type="checkbox"], input[type="radio"], select')) feel('tick'); }, true);
  }
  // How the phone is held: a phone with its rotation locked turns only if the app says so
  async function holdScreen() {
    const now = await ipcRenderer.invoke('orre:screen');
    let shown;
    const rows = [['auto', 'Follow the device', 'Turns as you turn it, when auto-rotate is on in Android.'], ['upright', 'Vertical', 'The game at the top, the buttons under it.'],
      ['sideways', 'Sideways', 'The game fills the screen, the buttons over it.']].map(([way, name, about]) => {
      const row = make('button', { type: 'button', className: 'orre-file orre-choice', onclick: () => shown.close(() => ipcRenderer.invoke('orre:screen', way)) }, make('span', { textContent: name }), make('small', { textContent: about }));
      row.setAttribute('aria-pressed', String(way === now));
      return row;
    });
    shown = sheet('Screen', [make('div', { className: 'orre-files' }, ...rows), make('p', { className: 'orre-note', textContent: 'You can change it while a game waits here too: MENU in the game, then Screen.' })], [{ text: 'Close', act() {} }], () => {});
  }
  const when = at => new Date(at).toLocaleString([], { month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit', hour12: true });
  const long = seconds => { const m = Math.floor(seconds / 60), h = Math.floor(m / 60); return h ? `${h} h ${m % 60} min played` : `${m} min played`; };

  // The tab pressed, whole in a row of them that slides
  addEventListener('click', event => event.target.closest?.('.nav-tab, .settings-tab')?.scrollIntoView({ behavior: 'smooth', block: 'nearest', inline: 'center' }));

  // What lived in the bars a phone has no room for, at the rail's end
  whenBody(() => {
    const rail = document.querySelector('.nav-bar');
    for (const [id, text, icon] of [['orre-screen', 'Screen', 'M6 2.5h8v15H6zM9 15h2'], ['open-changelog', "What's new", 'M5 2.8h7.2L15.5 6v11.2H5z'], ['toggle-activity-log', 'Log', 'M3.5 5l4 4-4 4M9.5 14.5h7']]) {
      const from = document.getElementById(id);
      if (!rail || (!from && id !== 'orre-screen')) continue;
      const button = make('button', { type: 'button', className: 'nav-tab orre-extra', onclick: () => from ? from.click() : holdScreen() });
      button.innerHTML = `<svg viewBox="0 0 20 20" aria-hidden="true"><path d="${icon}"/></svg><span></span>`;
      button.lastChild.textContent = text;
      rail.append(button);
      // the dot of a version's notes not read yet; reading them is what puts it out
      const unread = id === 'open-changelog' && document.getElementById('changelog-new');
      if (unread) {
        const dot = button.appendChild(make('i', { className: 'orre-dot' }));
        const same = () => { dot.hidden = unread.hidden; };
        same();
        new MutationObserver(same).observe(unread, { attributes: true, attributeFilter: ['hidden'] });
        button.addEventListener('click', () => setTimeout(() => ipcRenderer.invoke('changelog-seen').catch(() => {}), 3000));
      }
    }
    // A new version of the app on its releases page: a quiet Update tab with a dot, after Play. Nothing pops up
    let status = null;
    const said = { downloading: m => `Downloading... ${m.percent}%`, installing: () => 'Getting the install ready...',
      allow: () => 'Android asks once to let OrreiOS install its updates. Turn on Allow from this source, then come back here.',
      confirm: () => "Tap Update on Android's prompt. When it's done, open OrreiOS again.", installed: () => 'Updated. Open OrreiOS again.',
      cancelled: () => 'The update was cancelled. Tap Update to try again.', failed: m => m.message || "The update didn't finish." };
    ipcRenderer.on('orre:app-update-progress', (_event, message) => { if (status && said[message.state]) status.textContent = said[message.state](message); });
    const update = release => {
      if (!release.apk) return ipcRenderer.invoke('orre:app-update-install').catch(() => {});   // (an iPhone: the release page)
      status = make('p', { textContent: 'Starting the download...' });
      sheet(`Updating to ${release.version}`, [status, make('p', { className: 'orre-note', textContent: 'Your saves and settings stay. You can close this; the download goes on.' })],
        [{ text: 'Close', main: true, act() {} }], () => {});
      ipcRenderer.invoke('orre:app-update-install').catch(error => { status.textContent = String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, ''); });
    };
    const offer = release => {
      if (!release || !rail || rail.querySelector('.orre-update')) return;
      const notes = String(release.notes || '').split('\n').map(line => line.trim()).filter(Boolean).slice(0, 14).join('\n');
      const size = release.size ? ` (${Math.round(release.size / 1e6)} MB)` : '';
      const tab = make('button', { type: 'button', className: 'nav-tab orre-extra orre-update', onclick: () => sheet(`OrreiOS ${release.version} is out`,
        [make('p', { className: 'orre-note', textContent: `You have ${release.now}. Updating keeps your saves and settings.` }), make('pre', { className: 'orre-update-notes', textContent: notes })],
        [{ text: 'Later', act() {} }, { text: release.apk ? `Update${size}` : 'Get it', main: true, act: () => update(release) }], () => {}) });
      tab.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M10 3v9.5M6 8.5l4 4 4-4M4 16.5h12"/></svg><span></span><i class="orre-dot" aria-hidden="true"></i>';
      tab.querySelector('span').textContent = 'Update';
      tab.setAttribute('aria-label', `Update OrreiOS to ${release.version}`);
      const first = rail.querySelector('.nav-tab');
      if (first) first.after(tab); else rail.prepend(tab);
    };
    ipcRenderer.invoke('orre:app-update').then(offer).catch(() => {});
    ipcRenderer.on('orre:app-update', (_event, release) => offer(release));
    // Where the discs and saves are kept (Android: the phone or a card)
    ipcRenderer.invoke('orre:storage').then(first => {
      if (!first || !rail) return;
      const size = bytes => bytes >= 1e9 ? `${(bytes / 1e9).toFixed(1)} GB` : `${Math.max(1, Math.round(bytes / 1e6))} MB`;
      const failed = error => sheet("Couldn't move them", [make('p', { textContent: String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '') })], [{ text: 'OK', main: true, act() {} }], () => {});
      const confirm = (place, here, used) => {
        const room = place.free == null || place.free > used + 200e6;
        sheet(`Move to ${place.name}?`, [make('p', { textContent: room
          ? `Your discs, saves and the files you added (${size(used)}) move from ${here.name} to ${place.name}. OrreDROID restarts to move them, which takes a few minutes. Models and caches stay on the phone.`
          : `There isn't room. Your files need ${size(used + 200e6)}, and ${place.name} has ${size(place.free)} free.` })],
        room ? [{ text: 'Cancel', act() {} }, { text: 'Move', main: true, act: () => ipcRenderer.invoke('orre:storage-move', place.id).catch(failed) }] : [{ text: 'OK', main: true, act() {} }], () => {});
      };
      const show = async () => {
        const { used, places } = await ipcRenderer.invoke('orre:storage');
        const here = places.find(place => place.here) || places[0];
        let shown;
        const rows = places.map(place => {
          const about = [place.free == null ? '' : `${size(place.free)} free`, place.here ? `your games are here (${size(used)})` : ''].filter(Boolean).join(' · ');
          const row = make('button', { type: 'button', className: 'orre-file orre-choice', onclick: () => place.here || shown.close(() => confirm(place, here, used)) },
            make('span', { textContent: place.name }), make('small', { textContent: about }));
          row.setAttribute('aria-pressed', String(place.here));
          return row;
        });
        shown = sheet('Storage', [make('div', { className: 'orre-files' }, ...rows), make('p', { className: 'orre-note', textContent: places.length > 1
          ? 'Where your discs, saves and added files are kept.'
          : 'Put in an SD card to keep your games on it. Discs are about 1.4 GB each.' })], [{ text: 'Close', act() {} }], () => {});
      };
      const button = make('button', { type: 'button', className: 'nav-tab orre-extra', onclick: () => show().catch(failed) });
      button.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M7 2.5h7.5v15h-10V5zM8.5 5.5v2.5M11 5.5v2.5M13.5 5.5v2.5"/></svg><span></span>';
      button.lastChild.textContent = 'Storage';
      const screenTab = rail.querySelector('.orre-extra');   // (beside Screen)
      if (screenTab) screenTab.after(button); else rail.append(button);
      const report = make('button', { type: 'button', className: 'nav-tab orre-extra orre-report-tab', onclick: () => reports.length ? myReports() : newReport() });
      newReport = () => problem(() => ipcRenderer.invoke('orre:report').catch(failed));
      report.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M5 2.8h7.2L15.5 6v11.2H5zM8 9h5M8 12h5M8 15h3"/></svg><span></span>';
      report.lastChild.textContent = 'Report';
      button.after(report);
      ipcRenderer.invoke('orre:talks').then(gotReports).catch(() => {});
      // The graphics driver (Android, Qualcomm chips): what is wrong, and then one driver after another until it isn't
      const drawing = () => {
        try {
          const gl = document.createElement('canvas').getContext('webgl'), about = gl.getExtension('WEBGL_debug_renderer_info');
          const name = gl.getParameter(about ? about.UNMASKED_RENDERER_WEBGL : gl.RENDERER);
          gl.getExtension('WEBGL_lose_context')?.loseContext();
          return String(name);
        } catch (_) { return ''; }
      };
      ipcRenderer.invoke('orre:driver', null, drawing()).then(offered => {
        if (!offered) return;
        const text = (textContent, className = '') => make('p', { textContent, className });
        const OK = [{ text: 'OK', main: true, act() {} }];
        const failed = error => sheet("That didn't work", [text(why(error))], OK, () => {});
        const choice = (name, about, onclick, on) => {
          const row = make('button', { type: 'button', className: 'orre-file orre-choice', onclick }, make('span', { textContent: name }), make('small', { textContent: about }));
          if (on !== undefined) row.setAttribute('aria-pressed', String(on));
          return row;
        };
        const megabytes = size => `${(size / 1e6).toFixed(1)} MB`;
        // Shows that something is on its way, and then what came of it
        const during = async (title, words, work, then) => {
          const wait = sheet(title, [text(words)], [], () => {});
          let done;
          try { const got = await work(); done = () => then(got); } catch (error) { done = () => failed(error); }
          wait.close(done);
        };
        const CAREFUL = "Drivers for your phone's chip are still experimental. If other apps act up afterwards, restart your phone.";
        let newest = offered.newest;
        const trying = name => name
          ? sheet(`Now using ${name}`, [text("Start the game and see if it's better. When you close the game, we'll ask if it helped."), text('Your saves are not affected.', 'orre-note'), newest && text(CAREFUL, 'orre-note')], OK, () => {})
          : sheet("That's all of them", [text("There is no other driver to try for this device, so you are back on the one you had. Send a report, so the developer can look into it.")],
            [{ text: 'Close', act() {} }, { text: 'Report a problem', main: true, act: () => newReport() }], () => {});
        const next = work => during('One moment', 'Getting the next driver to try…', work, trying);
        const start = async () => {
          const now = await ipcRenderer.invoke('orre:driver');
          newest = now.newest;
          let shown;
          const wrong = (name, about, what) => choice(name, about, () => shown.close(() => next(() => ipcRenderer.invoke('orre:driver-try', what))));
          shown = sheet('Graphics driver', [text(now.failed ? `${now.name} couldn't start last time, so the games use your device's own driver.` : `A driver draws the game's picture. Now using: ${now.name}.`),
            text("What's wrong with the game?"),
            make('div', { className: 'orre-files' }, wrong('Something is missing or looks wrong', 'Text, characters, colours or whole pictures.', 'missing'),
              wrong('It freezes or closes', 'Or it never starts.', 'closes'), wrong('It is slow', '', 'slow'))],
            [{ text: 'All drivers', act: again }, { text: 'Close', act() {} }], () => {});
        };
        const pick = async () => {
          const now = await ipcRenderer.invoke('orre:driver');
          newest = now.newest;
          let shown;
          const row = (way, name, about) => choice(name, about, () => shown.close(() => ipcRenderer.invoke('orre:driver', way).catch(failed)), way === now.choice);
          const rows = [row('auto', 'Automatic', `Uses ${now.usual === 'turnip' ? 'Turnip' : "your device's own"} here.`), row('own', "Your device's own", 'What the maker of your device put in it.'),
            row('turnip', 'Turnip', now.newest ? "Comes with OrreDROID, but isn't made for your phone's chip." : 'Comes with OrreDROID.'),
            ...now.added.map(({ id, name }) => {
              const remove = make('button', { type: 'button', className: 'orre-file orre-remove', textContent: 'Remove', onclick: () => shown.close(() => sheet(`Remove ${name}?`,
                [text('To use it again you would add it again.')], [{ text: 'Cancel', act: again }, { text: 'Remove', main: true, act: () => ipcRenderer.invoke('orre:driver-remove', id).then(again, failed) }], again)) });
              remove.setAttribute('aria-label', `Remove ${name}`);
              return make('div', { className: 'orre-added' }, row(`added:${id}`, name, 'On this device.'), remove);
            }),
            ...now.ready.map(({ id, name, about, size }) => choice(name, `${about} Download, ${megabytes(size)}.`, () => shown.close(() =>
              during('One moment', `Getting ${name}…`, () => ipcRenderer.invoke('orre:driver-get', id), () => sheet(`Now using ${name}`, [text('It is used from the next start of the game.'), newest && text(CAREFUL, 'orre-note')], OK, () => {}))), false))];
          shown = sheet('All drivers', [make('div', { className: 'orre-files' }, ...rows), text(now.failed ? `${now.name} couldn't start last time. Pick it again to retry, or pick another.`
            : 'A change counts from the next start of the game. Your saves are not affected.', 'orre-note')],
            [{ text: 'Back', act: () => start().catch(failed) }, { text: 'Add your own', act: () => ipcRenderer.invoke('orre:driver-add').catch(failed) }, { text: 'Close', main: true, act() {} }], () => {});
        };
        const again = () => pick().catch(failed);
        ipcRenderer.on('orre:driver-added', (_event, message) => message.added ? again() : sheet("Couldn't add that driver", [text(message.failed)], [{ text: 'OK', main: true, act: again }], again));
        // The game was played with a driver on trial
        let asking = false;
        const ask = async () => {
          const trial = asking ? null : await ipcRenderer.invoke('orre:driver-ask');
          if (!trial || asking) return;
          asking = true;
          const answer = how => () => { asking = false; return ipcRenderer.invoke('orre:driver-answer', how); };
          const other = { text: 'Try the next one', act: () => next(answer('next')) }, back = { text: 'Go back', act: () => answer('back')().catch(failed) };
          if (trial.failed) return sheet(`${trial.name} couldn't start`, [text("It doesn't work on this device, so the game used your device's own driver.")], [back, { ...other, main: true }], answer('back'));
          sheet('Did that fix it?', [text(`You played with ${trial.name}.`)], [back, other, { text: 'Yes, keep it', main: true, act: () => answer('keep')().catch(failed) }], () => { asking = false; });
        };
        ipcRenderer.on('orre:driver-ask', () => ask().catch(() => {}));
        ask().catch(() => {});
        const driver = make('button', { type: 'button', className: 'nav-tab orre-extra', onclick: () => start().catch(failed) });
        driver.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M5.5 5.5h9v9h-9zM8 2.5v3M12 2.5v3M8 14.5v3M12 14.5v3M2.5 8h3M2.5 12h3M14.5 8h3M14.5 12h3"/></svg><span></span>';
        driver.lastChild.textContent = 'Driver';
        button.after(driver);
      }).catch(() => {});
    }).catch(() => {});
    // A game that waits under the launcher (MENU in it): the way back is where Play was, and at the rail's top
    const play = document.getElementById('play'), primary = play?.closest('.launch-primary');
    const back = () => ipcRenderer.invoke('orre:back');
    const end = async () => {
      const { on, list: [last] } = await ipcRenderer.invoke('orre:autosaves', game.id).catch(() => ({ list: [] }));
      sheet('End the game?', [make('p', { textContent: last && on ? `What you did since your last save is lost.\nLast auto save: ${[last.place, when(last.savedAt)].filter(Boolean).join(', ')}.` : "What you haven't saved in the game is lost." })],
      [{ text: 'Cancel', act() {} }, { text: 'End game', main: true, act: () => ipcRenderer.invoke('orre:over') }], () => {});
    };
    const railBack = make('button', { type: 'button', className: 'nav-tab orre-back', onclick: back });
    railBack.innerHTML = '<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M6 3.8v12.4L16 10z"/></svg><span>Game</span>';
    rail?.prepend(railBack);
    const waiting = make('div', { className: 'orre-waiting' }, make('button', { type: 'button', className: 'play', textContent: 'Back to game', onclick: back }),
      make('button', { type: 'button', className: 'orre-end', textContent: 'End game', onclick: end }), make('small', {}));
    primary?.after(waiting);
    let game = { paused: false, used: false };
    const showGame = state => {
      game = state;
      root.classList.toggle('orre-paused', state.paused);
      waiting.lastChild.textContent = `${state.name} is paused. Settings you change now count from its next start.`;
    };
    ipcRenderer.on('orre:game', (_event, state) => showGame(state));
    const asked = ipcRenderer.invoke('orre:game').then(state => { showGame(state); return state; });
    addEventListener('click', event => {
      if (!game.used || game.paused || !event.target.closest?.('#play, #play-menu button')) return;
      event.preventDefault(); event.stopImmediatePropagation();
      sheet('Open OrreiOS again to play', [make('p', { textContent: "iPhone doesn't let an app start a second game by itself. OrreiOS closes now. Tap its icon again and the game starts right away." })],
        [{ text: 'Cancel', act() {} }, { text: 'Close OrreiOS', main: true, act: () => ipcRenderer.invoke('orre:close') }], () => {});
    }, true);
    // and here it starts
    asked.then(async state => {
      for (let i = 0; state.playNext && play && i < 100; i++) {
        await wait(100);
        if (!play.disabled && document.getElementById('page-home')?.classList.contains('ready-mode')) return play.click();
      }
    }, () => {});

    // The Pokédex shows no Pokémon when its list came while another page was open. A phone reads for seconds, so that is
    // soon done: the first one is picked when the page shows again
    const dex = document.getElementById('page-pokedex');
    if (dex) new MutationObserver(() => {
      if (!dex.hidden && !dex.querySelector('#pokedex-list .selected')) dex.querySelector('#pokedex-list button')?.click();
    }).observe(dex, { attributes: true, attributeFilter: ['hidden'] });

    // The auto saves, under the player's own saves: each can be kept as a save of its own, or deleted
    const savesPage = document.getElementById('page-saves'), ownSaves = savesPage?.querySelector('.save-slots');
    if (ownSaves) {
      const box = make('input', { type: 'checkbox' }), rowsOf = make('div', { className: 'save-slot-list', role: 'list' }), note = make('p', { className: 'helper', role: 'status' });
      const title = make('h2', { className: 'group-title orre-auto', textContent: 'Auto saves' });
      const label = make('label', { className: 'switch' }, make('span', {}, make('strong', { textContent: 'Auto save' }),
        make('small', { textContent: 'The game saves by itself as you play, and when you leave. Auto saves have places of their own and never go over your saves. A change counts from the next start of the game.' })), box, make('i', {}));
      ownSaves.after(title, make('div', { className: 'settings-group orre-auto' }, label, rowsOf, note));
      const chosen = () => document.querySelector('.game-tab[aria-pressed="true"]')?.dataset.game || 'colosseum';
      const act = async (channel, id, ...args) => {
        try { const answer = await ipcRenderer.invoke(channel, id, ...args); if (id === chosen()) showAuto(answer); return answer; }
        catch (error) { note.textContent = error.message.replace(/^.*?Error: /, ''); return null; }
      };
      const showAuto = ({ game: id, on, list, playing, damaged }) => {
        box.checked = on;
        note.textContent = [list.length ? '' : on ? 'None yet. The first one comes a minute or so into the game.' : 'Off, and none are kept.',
          list.length && playing ? 'End the game to keep one as a save.' : '',
          damaged.length ? `Save ${damaged.join(' and ')} could not be read once, so its newest auto save took its place. The old file is under Restore a backup, as Backup.` : ''].filter(Boolean).join(' ');
        rowsOf.replaceChildren(...list.map(each => {
          const keep = make('button', { type: 'button', className: 'subtle', textContent: 'Keep', disabled: playing, onclick: async () => {
            keep.disabled = true;
            const answer = await act('orre:autosave-keep', id, each.slot, each.id);
            if (!answer) return;
            note.textContent = `Kept as save ${answer.kept}. It is yours now: auto saves never go over it.`;
            if (typeof sync === 'function') sync();   // (the launcher's own list, above)
          } });
          const remove = make('button', { type: 'button', className: 'subtle danger', textContent: 'Delete', onclick: () => sheet('Delete this auto save?', [make('p', { textContent: `${each.place || 'Auto save'}, ${when(each.savedAt)}. Your own saves stay as they are.` })],
            [{ text: 'Cancel', act() {} }, { text: 'Delete', main: true, act: () => act('orre:autosave-delete', id, each.slot, each.id) }], () => {}) });
          const row = make('div', { className: 'save-slot' }, make('span', { className: 'save-slot-number', textContent: String(each.slot) }),
            make('div', { className: 'save-slot-text' }, make('strong', { textContent: each.place || 'Auto save' }),
              make('small', { textContent: [each.trainer, long(each.played), when(each.savedAt)].filter(Boolean).join(' · ') })),
            make('div', { className: 'save-slot-actions' }, keep, remove));
          row.setAttribute('role', 'listitem');
          return row;
        }));
      };
      box.onchange = () => act('orre:autosaves-on', chosen(), box.checked);
      const lookAgain = () => {
        if (!savesPage.hidden) act('orre:autosaves', chosen());
      };
      new MutationObserver(lookAgain).observe(savesPage, { attributes: true, attributeFilter: ['hidden'] });
      new MutationObserver(lookAgain).observe(document.getElementById('save-slot-list'), { childList: true });   // (one was deleted, or made)
      for (const tab of document.querySelectorAll('.game-tab')) new MutationObserver(lookAgain).observe(tab, { attributes: true, attributeFilter: ['aria-pressed'] });   // (the other game's)
      ipcRenderer.on('orre:game', lookAgain);
      addEventListener('focus', lookAgain);
      lookAgain();
    }

    // Battle Revolution's and the 3DS games' models come made, from Orre Launcher on a computer (models.js): one row for
    // them in Settings and in the guide, in place of the disc and the ROM it makes them from
    const rows = [];
    for (const [id, inside] of [['pbr-row', 'path-row'], ['guide-source-pbr', 'guide-source chosen']]) {
      const before = document.getElementById(id);
      if (!before) continue;
      const note = make('span', { className: 'small-path' }), button = make('button', { type: 'button', className: 'subtle', textContent: 'Import' });
      const row = make('div', { className: `${inside} orre-models` }, make('div', {}, make('strong', { textContent: 'Pokémon models file' }), note), make('div', { className: 'actions' }, button));
      before.before(row);
      rows.push({ note, button });
      button.onclick = bringModels;
    }
    const guideNote = document.querySelector('#guide-page-models > .guide-note');
    if (guideNote) guideNote.textContent = 'Models are made by Orre Launcher on a computer, from your own disc and ROM. Change any of this under Settings → Later generations → Pokémon models.';
    const say = (text, busy) => { for (const row of rows) { row.note.textContent = text; row.button.disabled = Boolean(busy); } };
    const showModels = have => say(have.battleRevolution || have.ds ? `Ready: ${have.battleRevolution} from Battle Revolution, ${have.ds} from the 3DS games.`
      : 'Models, icons and cries made by Orre Launcher on your computer, in one zip file. Until then, later Pokémon are Substitute dolls.');
    async function bringModels() {
      try {
        say('Choosing…', true);
        const have = await ipcRenderer.invoke('orre:bring-models');
        showModels(have || await ipcRenderer.invoke('orre:models'));
        if (have) sheet('Models are ready', [make('p', { textContent: `${have.battleRevolution} from Battle Revolution and ${have.ds} from the 3DS games. Turn on the generations you want under Settings, Later generations.` })],
          [{ text: 'OK', main: true, act: () => location.reload() }], () => location.reload());
      } catch (error) { say(error.message.replace(/^.*?Error: /, '')); }
    }
    ipcRenderer.on('orre:models-part', (_event, part) => say(`Unpacking: ${Math.round(part * 100)}%. Keep OrreiOS open.`, true));
    if (rows.length) ipcRenderer.invoke('orre:models').then(showModels, () => {});
    // Pokemon packs, brought as a zip and removed here (packs.js), beside the Pokédex's own buttons for them
    const packButtons = document.querySelector('.pokedex-pack-actions');
    if (packButtons) {
      const said = error => sheet("That didn't work", [make('p', { textContent: String(error?.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '') })], [{ text: 'OK', main: true, act() {} }], () => {});
      const readAgain = () => document.getElementById('pokedex-reload')?.click();
      const bringPack = make('button', { type: 'button', className: 'subtle', textContent: 'Import pack', title: 'Add Pokémon made by you or others, from a zip file' });
      const removePack = make('button', { type: 'button', className: 'subtle', textContent: 'Remove pack', hidden: true });
      packButtons.prepend(bringPack, removePack);
      const showPacks = packs => { removePack.hidden = !packs.length; };
      const lookAtPacks = () => ipcRenderer.invoke('orre:packs').then(showPacks, () => {});
      bringPack.onclick = async () => {
        bringPack.disabled = true;
        try {
          const brought = await ipcRenderer.invoke('orre:pack-bring');
          if (!brought) return;
          readAgain();
          const names = brought.flatMap(pack => pack.pokemon), some = names.slice(0, 12).join(', ');
          sheet(brought.length === 1 ? `${brought[0].name} is in` : `${brought.length} packs are in`, [make('p', { textContent: `${names.length} Pokémon: ${some}${names.length > 12 ? ' and more' : ''}.` }),
            make('p', { textContent: 'To meet them, turn on the randomizer with Pokémon packs on. In Colosseum you can also start a New Game, answer No to beginning with Espeon and Umbreon, and pick one.' }),
            make('p', { className: 'orre-note', textContent: "If one can't be used, the Pokédex says why at its top." })], [{ text: 'OK', main: true, act() {} }], () => {});
        } catch (error) { said(error); } finally { bringPack.disabled = false; lookAtPacks(); }
      };
      removePack.onclick = async () => {
        const packs = await ipcRenderer.invoke('orre:packs').catch(() => []);
        let open = null;
        const rows = packs.map(pack => make('button', { type: 'button', className: 'secondary', textContent: `${pack.name} (${pack.pokemon.length} Pokémon)`, onclick: () => open.close(() =>
          sheet(`Remove ${pack.name}?`, [make('p', { textContent: "Its Pokémon in your saves are hidden until you import it again, and the game may save over them. If your whole party is from this pack, you'd have no Pokémon to battle with." })],
            [{ text: 'Cancel', act() {} }, { text: 'Remove', main: true, act: () => ipcRenderer.invoke('orre:pack-remove', pack.folder).then(left => { showPacks(left); readAgain(); }, said) }], () => {})) }));
        open = sheet('Which pack?', [make('div', { className: 'orre-packs' }, ...rows)], [{ text: 'Cancel', act() {} }], () => {});
      };
      const packsPage = document.getElementById('page-pokedex');
      if (packsPage) new MutationObserver(() => { if (!packsPage.hidden) lookAtPacks(); }).observe(packsPage, { attributes: true, attributeFilter: ['hidden'] });
      lookAtPacks();
    }
    // No other app sees this one's folder on Android: a song is replaced with the button beside it, and a pack with Import
    for (const id of ['pokedex-open-packs', 'jukebox-soundtrack']) document.getElementById(id)?.style.setProperty('display', 'none', 'important');
    // The keyboard's page over the game is the live stats here (host/touch.c)
    const stats = document.getElementById('overlay')?.closest('label');
    if (stats) {
      stats.querySelector('strong').textContent = 'Live stats';
      stats.querySelector('small').textContent = "Frame rate, frame times, memory, battery and heat over the game. EDIT in the game moves and resizes them, or shows the frame rate alone.";
    }
  });
})();
