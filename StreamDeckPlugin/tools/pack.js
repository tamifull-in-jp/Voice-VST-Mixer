'use strict';
/*
 * Validate the plugin folder and pack it into a distributable
 * .streamDeckPlugin file (a zip whose root contains the .sdPlugin
 * folder). Zero dependencies so it runs offline with plain Node.js:
 *
 *   node tools/pack.js
 *
 * Output: dist/jp.tamifull.tvvsm.streamDeckPlugin
 * The zip is deterministic (sorted entries, fixed timestamps), so the
 * SHA-256 printed here is reproducible from the same source tree.
 */
const fs = require('node:fs');
const path = require('node:path');
const zlib = require('node:zlib');
const crypto = require('node:crypto');

const ROOT = path.join(__dirname, '..');
const PLUGIN_DIR_NAME = 'jp.tamifull.tvvsm.sdPlugin';
const PLUGIN_DIR = path.join(ROOT, PLUGIN_DIR_NAME);
const OUT_FILE = path.join(ROOT, 'dist', 'jp.tamifull.tvvsm.streamDeckPlugin');

/* ---------------- validation ---------------- */

function fail(message) {
  console.error('ERROR: ' + message);
  process.exit(1);
}

function checkFile(relativePath, what) {
  const full = path.join(PLUGIN_DIR, relativePath);
  if (!fs.existsSync(full) || !fs.statSync(full).isFile()) {
    fail(what + ' not found: ' + relativePath);
  }
}

function checkIcon(basePath, what) {
  // Manifest icon paths omit the extension; @2x is the retina variant.
  checkFile(basePath + '.png', what);
  checkFile(basePath + '@2x.png', what + ' (@2x)');
}

function validateManifest() {
  const manifestPath = path.join(PLUGIN_DIR, 'manifest.json');
  let manifest;
  try {
    manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
  } catch (err) {
    fail('manifest.json is not valid JSON: ' + err.message);
  }
  if (manifest.UUID !== 'jp.tamifull.tvvsm') fail('manifest UUID must be jp.tamifull.tvvsm');
  if (PLUGIN_DIR_NAME !== manifest.UUID + '.sdPlugin') {
    fail('plugin folder name must be <UUID>.sdPlugin');
  }
  for (const field of ['Name', 'Version', 'Author', 'Description', 'Icon',
    'Category', 'CategoryIcon', 'CodePath', 'UUID', 'SDKVersion',
    'Software', 'OS', 'Actions']) {
    if (manifest[field] === undefined) fail('manifest is missing "' + field + '"');
  }
  if (!Array.isArray(manifest.Actions) || manifest.Actions.length === 0) {
    fail('manifest Actions must be a non-empty array');
  }
  checkIcon(manifest.Icon, 'plugin Icon');
  checkIcon(manifest.CategoryIcon, 'CategoryIcon');
  checkFile(manifest.CodePath, 'CodePath');
  if (manifest.PropertyInspectorPath) {
    checkFile(manifest.PropertyInspectorPath, 'PropertyInspectorPath');
  }
  for (const action of manifest.Actions) {
    if (!action.UUID || !action.UUID.startsWith(manifest.UUID + '.')) {
      fail('action UUID must start with the plugin UUID: ' + action.UUID);
    }
    checkIcon(action.Icon, 'action Icon (' + action.UUID + ')');
    if (action.PropertyInspectorPath) {
      checkFile(action.PropertyInspectorPath, 'action PropertyInspectorPath');
    }
    if (!Array.isArray(action.States) || action.States.length === 0) {
      fail('action ' + action.UUID + ' has no States');
    }
    for (const state of action.States) checkIcon(state.Image, 'state Image');
  }
  // No bundled profile on purpose: a .streamDeckProfile must be
  // exported from the Stream Deck app on a real device, and every key
  // would still need its TVVSM button chosen by hand. Users place the
  // action on any key of any existing page instead. See README.md.
  if (manifest.Profiles !== undefined) {
    fail('manifest Profiles is set; bundled profiles are intentionally not used (see README)');
  }
  return manifest;
}

function checkJsSyntax() {
  const { execFileSync } = require('node:child_process');
  const files = [];
  (function walk(dir) {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (entry.name.endsWith('.js')) files.push(full);
    }
  })(PLUGIN_DIR);
  for (const file of files) {
    try {
      execFileSync(process.execPath, ['--check', file], { stdio: 'pipe' });
    } catch (err) {
      fail('JS syntax error in ' + path.relative(ROOT, file) + '\n' +
        String(err.stderr || err.message));
    }
  }
  return files.length;
}

/* ---------------- deterministic zip writer ---------------- */

const CRC_TABLE = (() => {
  const table = new Int32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    table[n] = c;
  }
  return table;
})();

function crc32(buffer) {
  let crc = 0xffffffff;
  for (let i = 0; i < buffer.length; i++) {
    crc = CRC_TABLE[(crc ^ buffer[i]) & 0xff] ^ (crc >>> 8);
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function collectFiles(dir, prefix, out) {
  const entries = fs.readdirSync(dir, { withFileTypes: true })
    .sort((a, b) => a.name.localeCompare(b.name));
  for (const entry of entries) {
    const full = path.join(dir, entry.name);
    const arcName = prefix + '/' + entry.name;
    if (entry.isDirectory()) collectFiles(full, arcName, out);
    else if (entry.isFile()) out.push({ full, arcName });
  }
  return out;
}

function buildZip(files) {
  // Fixed DOS timestamp (2026-01-01 00:00:00) for reproducibility.
  const dosTime = 0;
  const dosDate = ((2026 - 1980) << 9) | (1 << 5) | 1;
  const localParts = [];
  const centralParts = [];
  let offset = 0;

  for (const { full, arcName } of files) {
    const data = fs.readFileSync(full);
    const compressed = zlib.deflateRawSync(data, { level: 9 });
    const useDeflate = compressed.length < data.length;
    const stored = useDeflate ? compressed : data;
    const method = useDeflate ? 8 : 0;
    const crc = crc32(data);
    const nameBuffer = Buffer.from(arcName, 'utf8');

    const local = Buffer.alloc(30);
    local.writeUInt32LE(0x04034b50, 0);
    local.writeUInt16LE(20, 4);            // version needed
    local.writeUInt16LE(0x0800, 6);        // UTF-8 filename flag
    local.writeUInt16LE(method, 8);
    local.writeUInt16LE(dosTime, 10);
    local.writeUInt16LE(dosDate, 12);
    local.writeUInt32LE(crc, 14);
    local.writeUInt32LE(stored.length, 18);
    local.writeUInt32LE(data.length, 22);
    local.writeUInt16LE(nameBuffer.length, 26);
    local.writeUInt16LE(0, 28);            // extra length
    localParts.push(local, nameBuffer, stored);

    const central = Buffer.alloc(46);
    central.writeUInt32LE(0x02014b50, 0);
    central.writeUInt16LE(20, 4);          // version made by
    central.writeUInt16LE(20, 6);          // version needed
    central.writeUInt16LE(0x0800, 8);
    central.writeUInt16LE(method, 10);
    central.writeUInt16LE(dosTime, 12);
    central.writeUInt16LE(dosDate, 14);
    central.writeUInt32LE(crc, 16);
    central.writeUInt32LE(stored.length, 20);
    central.writeUInt32LE(data.length, 24);
    central.writeUInt16LE(nameBuffer.length, 28);
    central.writeUInt32LE(offset, 42);
    centralParts.push(central, nameBuffer);

    offset += local.length + nameBuffer.length + stored.length;
  }

  const centralSize = centralParts.reduce((sum, part) => sum + part.length, 0);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0);
  end.writeUInt16LE(files.length, 8);
  end.writeUInt16LE(files.length, 10);
  end.writeUInt32LE(centralSize, 12);
  end.writeUInt32LE(offset, 16);

  return Buffer.concat([...localParts, ...centralParts, end]);
}

/* ---------------- main ---------------- */

const manifest = validateManifest();
const jsCount = checkJsSyntax();
console.log('manifest OK: ' + manifest.Name + ' ' + manifest.Version +
  ' (' + manifest.UUID + '), ' + manifest.Actions.length + ' action(s)');
console.log('JS syntax OK: ' + jsCount + ' file(s)');

const files = collectFiles(PLUGIN_DIR, PLUGIN_DIR_NAME, []);
const zip = buildZip(files);
fs.mkdirSync(path.dirname(OUT_FILE), { recursive: true });
fs.writeFileSync(OUT_FILE, zip);

const sha256 = crypto.createHash('sha256').update(zip).digest('hex');
console.log('packed ' + files.length + ' file(s) -> ' + path.relative(ROOT, OUT_FILE));
for (const { full, arcName } of files) {
  console.log('  ' + arcName + '  (' + fs.statSync(full).size + ' bytes)');
}
console.log('size:   ' + zip.length + ' bytes');
console.log('sha256: ' + sha256);
