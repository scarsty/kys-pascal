const assert = require('node:assert/strict');
const backup = require('./save-backup.js');
// Realistic binary payloads exercise chunked base64 conversion and all byte values.
const sizes = {r: 2, s: 1024 * 1024, d: 4};
const source = {};
for (const slot of [1, 11]) {
  for (const prefix of ['r', 's', 'd']) {
    source[prefix + slot + '.grp'] = Uint8Array.from({length: sizes[prefix]}, (_, i) => (i + slot) % 256);
  }
}
source['kysmod.ini'] = new Uint8Array([1]);
source['r1.kys-save'] = new TextEncoder().encode('{"version":7}');
source['r12.grp'] = new Uint8Array([1]);
source['r1.grp.tmp'] = new Uint8Array([2]);
const fs = {
  readdir: () => Object.keys(source),
  readFile: path => source[path.slice('/persist/'.length)]
};
const encoded = backup.encode(fs, sizes);
const transport = JSON.parse(encoded);
assert.deepEqual(Object.keys(transport).sort(), ['files', 'game']);
const restored = Object.fromEntries(backup.decode(encoded, sizes));
assert.equal(Object.keys(restored).length, 6);
for (const name of Object.keys(restored)) assert.deepEqual(restored[name], source[name]);
const reject = files => assert.throws(() => backup.decode(JSON.stringify({game: 'kys-dragon', files}), sizes));
for (const name of ['../r1.grp', 'r0.grp', 'r12.grp', 'r20.grp', 'r1.kys-save', 'r1.grp.bak']) reject({[name]: 'AA=='});
for (const invalid of ['!!!!', '', 'AA=', 'AAAA=', '=AAA', 123, null]) reject({...transport.files, 'r1.grp': invalid});
reject({'r1.grp': 'AAA='}); // Missing s/d members.
reject({...transport.files, 'r1.grp': 'AA=='}); // Truncated member.
reject({...transport.files, 'd11.grp': 'AAAAAAA='}); // Extra bytes.
reject({...transport.files, 's11.grp': undefined});
reject([]);
reject({});
assert.throws(() => backup.decode('{"game":"other","files":{}}', sizes));
assert.throws(() => backup.decode('{', sizes));
const partialFs = {readdir: () => ['r1.grp'], readFile: () => source['r1.grp']};
assert.throws(() => backup.encode(partialFs, sizes));
assert.throws(() => backup.encode({readdir: () => []}, sizes));
console.log('PASS complete packed browser backup roundtrip, slot bounds and malformed input rejection');
