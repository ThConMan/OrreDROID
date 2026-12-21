// For trying the phone's launcher on a PC (node --require): takes from an ordinary Node what the phone's does not have
const Module = require('node:module'), compile = Module.prototype._compile, Decoder = globalThis.TextDecoder;
delete globalThis.Intl;
Module.prototype._compile = function (source, file) {
  if (/\\p\{/i.test(source.replace(/^\s*\/\/.*$/gm, '')) && !/ios_no_icu|polyfill\.js/.test(file)) throw new SyntaxError(`Invalid property name in ${file}`);
  return compile.call(this, source, file);
};
String.prototype.normalize = function () { return String(this); };
String.prototype.localeCompare = function (other) { return this < other ? -1 : this > other ? 1 : 0; };
Number.prototype.toLocaleString = function () { return String(this); };
globalThis.TextDecoder = class extends Decoder {
  constructor(label = 'utf-8', options = {}) {
    if (options.fatal) throw Object.assign(new TypeError('"fatal" option is not supported on Node.js compiled without ICU'), { code: 'ERR_NO_ICU' });
    if (!/^(utf-?8|utf-?16le)$/i.test(label)) throw new RangeError(`The "${label}" encoding is not supported`);
    super(label, options);
  }
};
