const assert = require('node:assert/strict');
const backup = require('./save-backup.js');
const sizes = {r: 2, s: 3, d: 4};
const source = {
  'r1.kys-save': new TextEncoder().encode('{"version":7,"opaque":"中文"}'),
  'r11.kys-save': Uint8Array.from({length: 1024 * 1024}, (_, i) => i % 256),
  'r20.grp': new Uint8Array([0, 255]),
  's20.grp': new Uint8Array([128, 0, 1]),
  'd20.grp': new Uint8Array([254, 253, 252, 251]),
  'kysmod.ini': new Uint8Array([1])
};
const fs = {
  readdir: () => Object.keys(source),
  readFile: path => source[path.slice('/persist/'.length)]
};
const encoded = backup.encode(fs, sizes);
const restored = Object.fromEntries(backup.decode(encoded, sizes));
for (const name of Object.keys(source).filter(name => name !== 'kysmod.ini')) assert.deepEqual(restored[name], source[name]);
assert.equal(restored['kysmod.ini'], undefined);
assert.equal(JSON.parse(encoded).version, 2);

const legacy = JSON.parse(encoded);
legacy.version = 1;
delete legacy.files['r1.kys-save'];
delete legacy.files['r11.kys-save'];
assert.equal(backup.decode(JSON.stringify(legacy), sizes).length, 3);
const reject = files => assert.throws(() => backup.decode(JSON.stringify({game: 'kys-dragon', version: 2, files}), sizes));
reject({'../r1.kys-save': 'AA=='});
reject({'r12.kys-save': 'AA=='});
reject({'r1.kys-save': '!!!!'});
reject({'r1.kys-save': ''});
reject({'r1.grp': 'AAA='}); // Missing s/d files.
reject({...legacy.files, 'r20.grp': 'AA=='}); // Wrong native size.
reject([]);
reject({});
assert.throws(() => backup.decode('{"game":"kys-dragon","version":3,"files":{}}', sizes));
console.log('Browser backup roundtrip and legacy validation passed');
