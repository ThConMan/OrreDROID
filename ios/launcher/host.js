'use strict';
// The line between this program and the app (host/ios_launcher.m): one JSON object a line, over a pair of connected
// sockets the app made (ORRE_FD). On a computer there is none, and what would be said is printed.
const { EventEmitter } = require('node:events');
const host = new EventEmitter();
const fd = Number(process.env.ORRE_FD);
if (Number.isInteger(fd) && fd > 2) {
  const socket = new (require('node:net').Socket)({ fd, readable: true, writable: true });
  let rest = '';
  socket.setEncoding('utf8');
  socket.on('data', text => {
    const lines = (rest + text).split('\n');
    rest = lines.pop();
    for (const line of lines) {
      if (!line) continue;
      const message = JSON.parse(line);
      host.emit(message.event, message);
    }
  });
  socket.on('error', error => console.error(`the app's line: ${error.message}`));
  host.say = message => socket.write(JSON.stringify(message) + '\n');
  host.phone = true;
} else {
  host.say = message => { console.log('APP', JSON.stringify(message).slice(0, 400)); host.emit('said', message); };
  host.phone = false;
}
module.exports = host;
