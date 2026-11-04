// The browser transports opaque save bytes. Game validates the payload on load.
const DragonSaveBackup = (() => {
  const currentName = /^r(?:[1-9]|10|11)\.kys-save$/;
  const legacyName = /^[rsd](?:[1-9]|1\d|20)\.grp$/;
  const maxSaveBytes = 256 * 1024 * 1024;
  const maxBackupBytes = 512 * 1024 * 1024;
  const validName = name => currentName.test(name) || legacyName.test(name);

  function validate(files, sizes) {
    if (!files.length) throw new Error('存档为空。');
    for (const [name, bytes] of files) {
      if (!validName(name) || !bytes.length || bytes.length > maxSaveBytes) throw new Error('存档内容不正确：' + name);
      if (legacyName.test(name)) {
        if (bytes.length !== sizes[name[0]]) throw new Error('存档数据长度不正确：' + name);
        for (const prefix of ['r', 's', 'd']) {
          if (!files.some(([other]) => other === prefix + name.slice(1))) throw new Error('存档缺少配套文件：' + name.slice(1));
        }
      }
    }
    return files;
  }

  function encode(fs, sizes) {
    const entries = validate(fs.readdir('/persist').filter(validName).map(name =>
      [name, fs.readFile('/persist/' + name)]), sizes);
    const files = {};
    let size = 1024;
    for (const [name, bytes] of entries) {
      size += 4 * Math.ceil(bytes.length / 3) + name.length + 8;
      if (size > maxBackupBytes) throw new Error('存档文件过大。');
      let text = '';
      for (let offset = 0; offset < bytes.length; offset += 32768) text += String.fromCharCode(...bytes.subarray(offset, offset + 32768));
      files[name] = btoa(text);
    }
    return JSON.stringify({game: 'kys-dragon', version: 2, files});
  }

  function decode(text, sizes) {
    if (text.length > maxBackupBytes) throw new Error('存档文件过大。');
    const save = JSON.parse(text);
    if (!save || save.game !== 'kys-dragon' || ![1, 2].includes(save.version) ||
        !save.files || typeof save.files !== 'object' || Array.isArray(save.files)) throw new Error('不是有效的苍龙逐日存档。');
    const files = Object.entries(save.files).map(([name, data]) => {
      if (!validName(name) || (save.version === 1 && !legacyName.test(name)) || typeof data !== 'string' ||
          data.length > 4 * Math.ceil(maxSaveBytes / 3) || data.length % 4 || !/^[A-Za-z0-9+/]*={0,2}$/.test(data)) throw new Error('存档内容不正确。');
      return [name, Uint8Array.from(atob(data), c => c.charCodeAt(0))];
    });
    // Validate every file before the caller writes anything to persistent storage.
    return validate(files, sizes);
  }
  return {encode, decode, maxBackupBytes};
})();
if (typeof module !== 'undefined') module.exports = DragonSaveBackup;
