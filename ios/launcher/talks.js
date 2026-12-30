'use strict';
// The reports this player sent, and what they and the developer write to each other about them. Each report's key, which
// the server gave when it was sent, stays in the launcher's own folder: whoever has it can read that report's messages.
const fs = require('node:fs');
const path = require('node:path');

const MOST = 30;
const DONE = ['waiting', 'fixed', 'closed'];   // statuses worth telling the player of

module.exports = function talks(folder, { ask, say, live }) {
  const file = path.join(folder, 'my-reports.json');
  let mine = [];
  try { mine = JSON.parse(fs.readFileSync(file, 'utf8')).filter(each => each.id && each.key); } catch (_) { /* none yet */ }

  function save() {
    fs.writeFileSync(`${file}.new`, JSON.stringify(mine), { mode: 0o600 });
    fs.renameSync(`${file}.new`, file);
  }
  const last = each => each.messages.at(-1)?.number || 0;
  const isNew = each => each.messages.some(({ ours, number }) => ours && number > each.read) || (DONE.includes(each.status) && each.status !== each.told);
  const shown = ({ key, read, told, ...each }) => ({ ...each, news: isNew({ ...each, read, told }) });

  return {
    list: () => mine.map(shown),
    keep(id, key, said) {
      mine = [{ id, key, said, at: Date.now(), status: 'new', messages: [], read: 0, told: 'new' }, ...mine].slice(0, MOST);
      save();
    },
    // Asks the server. Answers whether there is something new
    async refresh() {
      if (!mine.length) return false;
      const answers = new Map((await ask(mine.map(({ id, key }) => ({ id, key })))).map(each => [each.id, each]));
      mine = mine.filter(({ id }) => !answers.get(id)?.gone);   // (deleted there, or older than 90 days)
      for (const each of mine) {
        const now = answers.get(each.id);
        if (now) Object.assign(each, { status: String(now.status), messages: now.messages });
      }
      save();
      return mine.some(isNew);
    },
    // The same for one that is open. Answers whether the developer is typing, and whether anything changed
    async live(id, typing) {
      const each = mine.find(one => one.id === id);
      if (!each) return { gone: true };
      let now;
      try { now = await live(id, each.key, { typing, after: last(each) }); } catch (error) {
        if (error.status !== 404) throw error;
        await this.refresh();
        return { gone: !mine.some(one => one.id === id), changed: true };
      }
      // (an answer sent meanwhile may have brought newer ones already)
      const newer = (now.messages?.at(-1)?.number || 0) > last(each), changed = newer || now.status !== each.status;
      if (newer) each.messages = now.messages;
      each.status = String(now.status);
      if (changed) save();
      return { typing: now.typing === true, changed };
    },
    read(id) {
      const each = mine.find(one => one.id === id);
      if (!each || (each.read === last(each) && each.told === each.status)) return;
      Object.assign(each, { read: last(each), told: each.status });
      save();
    },
    async answer(id, text) {
      const each = mine.find(one => one.id === id);
      if (!each) throw new Error("That report isn't there any more.");
      await say(id, each.key, text);
      await this.refresh();
    }
  };
};
