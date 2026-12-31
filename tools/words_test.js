'use strict';
// node tools/words_test.js LAUNCHER_SRC: every line ios/launcher/words.js changes is in that launcher, once
const missing = require('../ios/launcher/words').missing(process.argv[2]);
for (const each of missing) console.error(each);
console.log(missing.length ? `${missing.length} lines are not as words.js has them` : 'ok: every line is there once');
process.exit(missing.length ? 1 : 0);
