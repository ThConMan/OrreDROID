'use strict';
// The Turnip versions the Driver tab offers for a tap, and trying one after another until the game is right.
// Each is downloaded from the people who build it, and only taken if it is the very file that was looked at for this list.
const fs = require('node:fs');
const path = require('node:path');
const https = require('node:https');
const crypto = require('node:crypto');

const STEVEN = 'https://github.com/StevenMXZ/Adreno-Tools-Drivers/releases/download/', K11 = 'https://github.com/K11MCH1/AdrenoToolsDrivers/releases/download/';
// chips: the hundreds of the Adreno number. not: chips of those that the file doesn't know. In the order they are tried
const LIST = [
  { name: 'Turnip 27 for the newest chips', about: 'The most downloaded for chips like yours. Still experimental.', chips: [8], size: 2668050,
    url: `${STEVEN}v39/Turnip_Gen8_V39.zip`, sha256: '572e415c11b636ea2a4c4968c60a9b24e459302549c8ea38e814dbd07e40654d' },
  { name: 'Turnip 27 for the newest chips, December', about: 'Newer than the other one. Still experimental.', chips: [8], size: 2589370,
    url: `${STEVEN}v27-r4/Turnip_Gen8_V41.zip`, sha256: '7de273e2f306beaa3134d64e922f15ddd0a4a841a062e81b1d8a4877b4ae6906' },
  { name: 'Turnip 27 for Samsung', about: 'For Samsung phones where the picture tears or flickers.', chips: [7], maker: 'samsung', size: 2663729,
    url: `${STEVEN}v39/Turnip_v27.0.0-R2-Oneui.zip`, sha256: 'a397a00394aab5a5acc2901d98c98dcf9d2ac4169f12464d654eb51dab92ac03' },
  { name: 'Turnip 27', about: 'The newest here.', chips: [6, 7], size: 2591380,
    url: `${STEVEN}v40/Turnip_v27.0.0-R3.zip`, sha256: '3a3da776b614550fe8822363bfe7bacca8bc22a5e743d221c196333a54a07add' },
  { name: 'Turnip 25.3', about: "An older one. Try it if the newer ones don't help.", chips: [6, 7], not: [704, 710, 720, 722, 753], size: 3365701,
    url: `${K11}v25.3.0-rc.11/Turnip_v25.3.0_R11.zip`, sha256: '0452bdd5e966ca94b58ba7c489db3648df6715d862e38cfa939ec62625293b40' },
  { name: 'Turnip 24.3', about: 'The oldest here, for older phones.', chips: [6], size: 2236892,
    url: `${K11}v24.3.0_r9/turnip_v24.3.0_R9v2.zip`, sha256: '8a781186ed96d7f9b1620ae4caa508eb121b78af4b3777f0907dada34ce6714a' }
].map(each => ({ ...each, id: each.sha256.slice(0, 16) }));   // (the name DriverPackage.java keeps it under)

const chipOf = said => Number(/adreno[^0-9]*(\d{3})\b/i.exec(said || '')?.[1]) || 0;
const fits = (each, chip, maker) => each.chips.includes(Math.floor(chip / 100)) && !each.not?.includes(chip) && (!each.maker || each.maker === maker.toLowerCase());
const forChip = (chip, maker) => LIST.filter(each => fits(each, chip, maker));

// What to try, best first. The Turnip in the app needs no download, but its makers don't offer it for 8xx chips.
// A slow game is most often Turnip's doing, so then the device's own comes first
function order(wrong, chip, maker) {
  const made = forChip(chip, maker).map(({ id }) => `added:${id}`);
  const turnips = chip >= 800 ? made : ['turnip', ...made];
  return wrong === 'slow' ? ['own', ...turnips] : [...turnips, 'own'];
}

function get(url, to, { size, sha256 }, hops = 5) {
  return new Promise((resolve, reject) => {
    const lost = () => { fs.rmSync(to, { force: true }); reject(new Error("The download didn't finish. Check your internet and try again.")); };
    const request = https.get(url, { headers: { 'User-Agent': 'OrreDROID' }, timeout: 20000 }, response => {
      const next = response.headers.location;
      if (response.statusCode >= 300 && response.statusCode < 400 && next && hops) {
        response.resume();
        const there = new URL(next, url);
        return there.protocol === 'https:' ? get(there, to, { size, sha256 }, hops - 1).then(resolve, reject) : lost();
      }
      if (response.statusCode !== 200) {
        response.resume();
        return reject(new Error("That driver isn't where it was any more. Try another one."));
      }
      const parts = [];
      let length = 0;
      response.on('data', part => { if ((length += part.length) > size) request.destroy(new Error('too long')); else parts.push(part); });
      response.on('error', lost);
      response.on('end', () => {
        const file = Buffer.concat(parts);
        if (crypto.createHash('sha256').update(file).digest('hex') !== sha256) return reject(new Error("That driver isn't the one we checked, so it wasn't used. Try another one."));
        fs.writeFileSync(to, file);
        resolve(to);
      });
    });
    request.on('timeout', () => request.destroy(new Error('timeout')));
    request.on('error', lost);
  });
}

module.exports = { LIST, chipOf, forChip, order, get };
