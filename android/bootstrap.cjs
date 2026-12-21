'use strict';

try {
  require('./start.js');
} catch (error) {
  console.error(error);
  require('./host').say({ failed: error.message });
}
