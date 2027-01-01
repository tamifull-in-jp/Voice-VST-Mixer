'use strict';
/*
 * Zero-dependency tests: unit checks plus a full integration run with
 * mock Stream Deck and mock TVVSM WebSocket servers.
 *
 *   node test/run-tests.js
 *
 * Covers the audit points explicitly:
 *   - disconnected: grey key + 未接続 title, presses do nothing and
 *     are not replayed after reconnect
 *   - unassigned (no button selected): 未割り当て, presses do nothing
 *   - deleted / unknown button id: 未割り当て, presses do nothing,
 *     never falls through to a different button
 *   - momentary refcount across two keys on the same button
 *   - partial state (onCount < total), PI list sync, reconnect,
 *     willDisappear / shutdown releasing a held momentary button
 */
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const http = require('node:http');
const crypto = require('node:crypto');
const vm = require('node:vm');
const { spawn } = require('node:child_process');

const ROOT = path.join(__dirname, '..');
const PLUGIN_DIR = path.join(ROOT, 'jp.tamifull.tvvsm.sdPlugin');
const { FrameParser, encodeFrame, OP } = require(path.join(PLUGIN_DIR, 'lib', 'ws-client'));
const { parseColour, keyImageDataUri, labelNeedsMarquee, escapeXml } = require(path.join(PLUGIN_DIR, 'lib', 'key-image'));
const { normaliseButtons } = require(path.join(PLUGIN_DIR, 'lib', 'tvvsm-client'));

let passed = 0;
let failed = 0;
function check(label, condition, extra) {
  if (condition) {
    passed++;
    console.log('  ok   ' + label);
  } else {
    failed++;
    console.log('  FAIL ' + label + (extra ? ' -- ' + extra : ''));
  }
}
function sleep(ms) { return new Promise((resolve) => setTimeout(resolve, ms)); }
async function waitFor(label, predicate, timeoutMs = 6000) {
  const start = Date.now();
  for (;;) {
    const value = predicate();
    if (value) return value;
    if (Date.now() - start > timeoutMs) throw new Error('timeout waiting for: ' + label);
    await sleep(15);
  }
}

/* ---------------- unit tests ---------------- */

function unitTests() {
  console.log('unit: colour parsing');
  check('#rrggbb', JSON.stringify(parseColour('#ff8000')) === '{"r":255,"g":128,"b":0}');
  check('#rgb', JSON.stringify(parseColour('#f80')) === '{"r":255,"g":136,"b":0}');
  check('rgb()', JSON.stringify(parseColour('rgb(1, 2, 3)')) === '{"r":1,"g":2,"b":3}');
  check('number', JSON.stringify(parseColour(0x010203)) === '{"r":1,"g":2,"b":3}');
  check('invalid -> null', parseColour('not-a-colour') === null);
  check('undefined -> null', parseColour(undefined) === null);

  console.log('unit: key images');
  const modes = ['on', 'partial', 'off', 'disconnected', 'unassigned'];
  const uris = modes.map((mode) => keyImageDataUri({ colour: '#e03131', mode }));
  check('all modes are svg data URIs',
    uris.every((u) => u.startsWith('data:image/svg+xml;base64,')));
  check('all modes render differently', new Set(uris).size === modes.length);
  const grey = Buffer.from(
    keyImageDataUri({ mode: 'disconnected', label: 'TVVSM', sublabel: '未接続' }).split(',')[1], 'base64').toString('utf8');
  check('disconnected image has the slash mark', grey.includes('<line'));
  const unassigned = Buffer.from(
    keyImageDataUri({ mode: 'unassigned', label: '未割り当て' }).split(',')[1], 'base64').toString('utf8');
  check('unassigned image shows ?', unassigned.includes('>?<'));
  const labelled = Buffer.from(keyImageDataUri({ mode: 'on', label: 'BEEP' }).split(',')[1], 'base64').toString('utf8');
  check('label drawn large in image', labelled.includes('font-size="30"') && labelled.includes('>BEEP<'));
  check('long label needs marquee', labelNeedsMarquee('とても長いボタン名前です'));
  check('short label no marquee', !labelNeedsMarquee('BEEP'));
  const marqueeA = keyImageDataUri({ mode: 'on', label: 'とても長いボタン名前です', marqueeOffset: 0 });
  const marqueeB = keyImageDataUri({ mode: 'on', label: 'とても長いボタン名前です', marqueeOffset: 64 });
  check('marquee offset changes image', marqueeA !== marqueeB);
  check('label xml escaped', escapeXml('<a&"b">') === '&lt;a&amp;&quot;b&quot;&gt;');
  const custom = keyImageDataUri({ colour: '#123456', mode: 'on', label: 'X' });
  check('custom colour changes image', custom !== keyImageDataUri({ colour: '#e03131', mode: 'on', label: 'X' }));

  console.log('unit: button normalisation');
  const buttons = normaliseButtons([
    { id: 'a', name: 'A', colour: '#fff', onCount: 2, total: 2, momentary: false },
    { id: 'b', name: 'B', colour: '#fff', onCount: 1, total: 3, momentary: true },
    { id: 'c', name: 'C', onCount: 0, total: 1 },
    { name: 'no id' },
    null,
  ]);
  check('fully on', buttons.get('a').on === true && buttons.get('a').partial === false);
  check('partial', buttons.get('b').on === false && buttons.get('b').partial === true);
  check('off', buttons.get('c').on === false && buttons.get('c').partial === false);
  check('id-less entries skipped', buttons.size === 3);

  console.log('unit: websocket framing');
  const received = [];
  const parser = new FrameParser({
    onMessage: (data) => received.push(data.toString('utf8')),
    onPing: () => received.push('<ping>'),
    onClose: (code) => received.push('<close:' + code + '>'),
    onError: (err) => received.push('<error:' + err.message + '>'),
  });
  // Masked client-style frame, fed in two chunks.
  const frame = encodeFrame('hello', { mask: true });
  parser.push(frame.subarray(0, 3));
  parser.push(frame.subarray(3));
  // Fragmented message.
  parser.push(encodeFrame('frag', { mask: false, fin: false }));
  parser.push(encodeFrame('mented', { mask: false, opcode: OP.CONTINUATION }));
  // Large payload (64-bit length path is >64KiB; also try 16-bit path).
  const big = 'x'.repeat(70000);
  parser.push(encodeFrame(big, { mask: true }));
  parser.push(encodeFrame('y'.repeat(1000), { mask: false }));
  parser.push(encodeFrame(Buffer.alloc(0), { opcode: OP.PING, mask: false }));
  const closePayload = Buffer.alloc(2);
  closePayload.writeUInt16BE(1000, 0);
  parser.push(encodeFrame(closePayload, { opcode: OP.CLOSE, mask: false }));
  check('masked frame', received[0] === 'hello');
  check('fragmented message reassembled', received[1] === 'fragmented');
  check('70k payload', received[2] === big);
  check('1k payload', received[3] === 'y'.repeat(1000));
  check('ping + close surfaced', received[4] === '<ping>' && received[5] === '<close:1000>');

  console.log('unit: manifest + property inspector');
  const manifest = JSON.parse(
    fs.readFileSync(path.join(PLUGIN_DIR, 'manifest.json'), 'utf8'));
  check('plugin UUID', manifest.UUID === 'jp.tamifull.tvvsm');
  check('action UUID', manifest.Actions[0].UUID === 'jp.tamifull.tvvsm.quick-button');
  check('no bundled profile (dedicated page not required)',
    manifest.Profiles === undefined);
  check('CodePath exists', fs.existsSync(path.join(PLUGIN_DIR, manifest.CodePath)));
  const piHtml = fs.readFileSync(
    path.join(PLUGIN_DIR, 'ui', 'property-inspector.html'), 'utf8');
  check('PI exposes connectElgatoStreamDeckSocket',
    piHtml.includes('function connectElgatoStreamDeckSocket'));
  check('PI has button selector + disconnected label',
    piHtml.includes('buttonSelect') && piHtml.includes('TVVSM未接続'));
  const scriptMatch = /<script>([\s\S]*)<\/script>/.exec(piHtml);
  let piSyntaxOk = false;
  try {
    new vm.Script(scriptMatch[1]); // compile only, do not run
    piSyntaxOk = true;
  } catch { piSyntaxOk = false; }
  check('PI script syntax', piSyntaxOk);
}

/* ---------------- mock websocket server ---------------- */

const GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11';

function createMockServer(name) {
  const mock = {
    name,
    connections: [], // {socket, url, messages: []}
    server: null,
    port: null,
  };
  mock.server = http.createServer((req, res) => { res.writeHead(426); res.end(); });
  mock.server.on('upgrade', (req, socket) => {
    const key = req.headers['sec-websocket-key'];
    const accept = crypto.createHash('sha1').update(key + GUID).digest('base64');
    socket.write(
      'HTTP/1.1 101 Switching Protocols\r\n' +
      'Upgrade: websocket\r\nConnection: Upgrade\r\n' +
      'Sec-WebSocket-Accept: ' + accept + '\r\n\r\n');
    const conn = { socket, url: req.url, messages: [] };
    const parser = new FrameParser({
      onMessage: (data) => {
        try { conn.messages.push(JSON.parse(data.toString('utf8'))); }
        catch { conn.messages.push({ raw: data.toString('utf8') }); }
      },
      onPing: (data) => socket.write(encodeFrame(data, { opcode: OP.PONG, mask: false })),
      onClose: () => { try { socket.end(); } catch { /* gone */ } },
      onError: () => { try { socket.destroy(); } catch { /* gone */ } },
    });
    socket.on('data', (chunk) => parser.push(chunk));
    socket.on('error', () => {});
    mock.connections.push(conn);
  });
  mock.listen = () => new Promise((resolve) => {
    mock.server.listen(0, '127.0.0.1', () => {
      mock.port = mock.server.address().port;
      resolve(mock.port);
    });
  });
  mock.send = (conn, obj) => {
    conn.socket.write(encodeFrame(JSON.stringify(obj), { mask: false }));
  };
  mock.closeConnections = () => {
    for (const conn of mock.connections) {
      try { conn.socket.destroy(); } catch { /* gone */ }
    }
  };
  mock.close = () => new Promise((resolve) => {
    mock.closeConnections();
    mock.server.close(() => resolve());
  });
  return mock;
}

/* ---------------- integration test ---------------- */

async function integrationTest() {
  console.log('integration: mock Stream Deck + mock TVVSM');
  const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'tvvsm-sd-test-'));
  const discoveryPath = path.join(tmpDir, 'streamdeck.json');

  const sdMock = createMockServer('streamdeck');
  await sdMock.listen();
  let tvvsmMock = createMockServer('tvvsm');
  await tvvsmMock.listen();

  const plugin = spawn(process.execPath, [
    path.join(PLUGIN_DIR, 'bin', 'plugin.js'),
    '-port', String(sdMock.port),
    '-pluginUUID', 'jp.tamifull.tvvsm',
    '-registerEvent', 'registerPlugin',
    '-info', '{}',
  ], {
    env: { ...process.env, TVVSM_STREAMDECK_JSON: discoveryPath },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  let pluginLog = '';
  plugin.stdout.on('data', (d) => { pluginLog += d; });
  plugin.stderr.on('data', (d) => { pluginLog += d; });
  const pluginExit = new Promise((resolve) => plugin.on('exit', (code) => resolve(code)));

  const sdConn = () => sdMock.connections[0];
  const sdMessages = () => (sdConn() ? sdConn().messages : []);
  const lastTitle = (context) => {
    const titles = sdMessages().filter(
      (m) => m.event === 'setTitle' && m.context === context);
    return titles.length ? titles[titles.length - 1].payload.title : null;
  };
  const lastState = (context) => {
    const states = sdMessages().filter(
      (m) => m.event === 'setState' && m.context === context);
    return states.length ? states[states.length - 1].payload.state : null;
  };
  const lastImage = (context) => {
    const images = sdMessages().filter(
      (m) => m.event === 'setImage' && m.context === context);
    return images.length ? images[images.length - 1].payload.image : null;
  };
  const lastLabel = (context) => {
    const img = lastImage(context);
    return img ? Buffer.from(img.split(',')[1], 'base64').toString('utf8') : '';
  };
  const tvvsmConn = () => tvvsmMock.connections[tvvsmMock.connections.length - 1];
  const presses = () => tvvsmMock.connections
    .flatMap((c) => c.messages)
    .filter((m) => m.type === 'press');
  const sendSd = (obj) => sdMock.send(sdConn(), obj);
  const appear = (context, settings) => sendSd({
    event: 'willAppear',
    action: 'jp.tamifull.tvvsm.quick-button',
    context,
    device: 'test-device',
    payload: { settings, coordinates: { column: 0, row: 0 }, state: 0 },
  });

  try {
    await waitFor('plugin registration', () =>
      sdMessages().find((m) => m.event === 'registerPlugin' &&
        m.uuid === 'jp.tamifull.tvvsm'));
    check('plugin registers with Stream Deck', true);

    /* --- audit: disconnected (TVVSM not running yet) --- */
    appear('ctx-beep', { buttonId: 'beep' });
    await waitFor('disconnected title', () =>
      lastLabel('ctx-beep').includes('未接続'));
    check('disconnected: label shows 未接続', true, lastLabel('ctx-beep'));
    check('disconnected: grey image',
      lastImage('ctx-beep') === keyImageDataUri({ mode: 'disconnected', label: 'TVVSM', sublabel: '未接続' }), lastLabel('ctx-beep'));
    check('disconnected: state 0', lastState('ctx-beep') === 0);
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });
    await sleep(200);
    sendSd({ event: 'keyUp', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });

    /* --- TVVSM starts: discovery file + state push --- */
    fs.writeFileSync(discoveryPath, JSON.stringify({
      port: tvvsmMock.port, token: 'test-token-1', version: '0.64.18', pid: 4242,
    }));
    await waitFor('TVVSM connection', () => tvvsmMock.connections.length >= 1);
    check('connects to ws://127.0.0.1:port/?token=...',
      tvvsmConn().url === '/?token=test-token-1', tvvsmConn().url);
    await sleep(300);
    check('disconnected press is not replayed after connect', presses().length === 0,
      JSON.stringify(presses()));

    const stateV1 = {
      type: 'state', version: '0.64.18',
      buttons: [
        { id: 'beep', name: 'BEEP', colour: '#e03131', onCount: 0, total: 1, momentary: true },
        { id: 'mute', name: 'ミュート', colour: '#1971c2', onCount: 1, total: 2, momentary: false },
      ],
    };
    tvvsmMock.send(tvvsmConn(), stateV1);
    await waitFor('beep label', () => lastLabel('ctx-beep').includes('>BEEP<'));
    check('connected: label = button name, title empty', lastTitle('ctx-beep') === '');
    check('connected: off state 0', lastState('ctx-beep') === 0);
    check('connected: coloured off image',
      lastImage('ctx-beep') ===
        keyImageDataUri({ colour: '#e03131', mode: 'off', momentary: true, label: 'BEEP' }));

    /* --- audit: unassigned + deleted target --- */
    appear('ctx-none', {});
    appear('ctx-gone', { buttonId: 'deleted-id' });
    await waitFor('unassigned titles', () =>
      lastLabel('ctx-none').includes('未割り当て') && lastLabel('ctx-gone').includes('未割り当て'));
    check('unselected: 未割り当て label', true);
    check('deleted target: 未割り当て label', true);
    check('unassigned image',
      lastImage('ctx-none') === keyImageDataUri({ mode: 'unassigned', label: '未割り当て' }));
    for (const context of ['ctx-none', 'ctx-gone']) {
      sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context, payload: {} });
      await sleep(120);
      sendSd({ event: 'keyUp', action: 'jp.tamifull.tvvsm.quick-button', context, payload: {} });
    }
    await sleep(300);
    check('unselected/deleted presses send nothing', presses().length === 0,
      JSON.stringify(presses()));

    /* --- property inspector sync --- */
    sendSd({
      event: 'propertyInspectorDidAppear',
      action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep',
    });
    const piMsg = await waitFor('PI state push', () =>
      sdMessages().find((m) => m.event === 'sendToPropertyInspector' &&
        m.payload && m.payload.type === 'state' && m.payload.connected === true));
    check('PI receives connected + button list',
      piMsg.payload.buttons.length === 2 &&
      piMsg.payload.buttons[0].id === 'beep' &&
      piMsg.payload.buttons[0].momentary === true &&
      piMsg.payload.version === '0.64.18');
    const piCountBefore = sdMessages()
      .filter((m) => m.event === 'sendToPropertyInspector').length;
    sendSd({
      event: 'sendToPlugin', action: 'jp.tamifull.tvvsm.quick-button',
      context: 'ctx-beep', payload: { type: 'getState' },
    });
    await waitFor('PI getState reply', () =>
      sdMessages().filter((m) => m.event === 'sendToPropertyInspector').length >
        piCountBefore);
    check('PI getState is answered', true);

    /* --- momentary press + heartbeat + state sync --- */
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });
    await waitFor('press down', () =>
      presses().find((p) => p.id === 'beep' && p.down === true));
    check('keyDown -> {type:press, id:beep, down:true}', true);
    await waitFor('heartbeat', () =>
      tvvsmConn().messages.find((m) => m.type === 'heartbeat'), 3000);
    check('heartbeat is sent while connected', true);

    tvvsmMock.send(tvvsmConn(), {
      ...stateV1,
      buttons: [
        { ...stateV1.buttons[0], onCount: 1 },
        stateV1.buttons[1],
      ],
    });
    await waitFor('beep on state', () => lastState('ctx-beep') === 1, 'state='+lastState('ctx-beep')+' label='+lastLabel('ctx-beep'));
    check('state push -> setState 1 + on image',
      lastImage('ctx-beep') ===
        keyImageDataUri({ colour: '#e03131', mode: 'on', momentary: true, label: 'BEEP' }));

    /* --- momentary refcount: second key on same button --- */
    appear('ctx-beep2', { buttonId: 'beep' });
    await waitFor('second beep key rendered', () => lastLabel('ctx-beep2').includes('>BEEP<'));
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep2', payload: {} });
    await sleep(300);
    check('second key down does not re-send press down',
      presses().filter((p) => p.id === 'beep' && p.down === true).length === 1);
    sendSd({ event: 'keyUp', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });
    await sleep(300);
    check('releasing one of two keys does not send press up',
      presses().filter((p) => p.id === 'beep' && p.down === false).length === 0);
    sendSd({ event: 'keyUp', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep2', payload: {} });
    await waitFor('press up after both released', () =>
      presses().find((p) => p.id === 'beep' && p.down === false));
    check('releasing both keys sends press up', true);

    /* --- settings change to partial button + toggle press --- */
    sendSd({
      event: 'didReceiveSettings', action: 'jp.tamifull.tvvsm.quick-button',
      context: 'ctx-beep', payload: { settings: { buttonId: 'mute' } },
    });
    await waitFor('partial title', () =>
      lastLabel('ctx-beep').includes('ミュート'));
    check('partial: label marks ◐', lastLabel('ctx-beep').includes('◐'),
      lastLabel('ctx-beep'));
    check('partial: state 1 + partial image',
      lastState('ctx-beep') === 1 &&
      lastImage('ctx-beep') ===
        keyImageDataUri({ colour: '#1971c2', mode: 'partial', momentary: false, label: 'ミュート ◐' }));
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });
    sendSd({ event: 'keyUp', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep', payload: {} });
    await waitFor('toggle press pair', () =>
      presses().filter((p) => p.id === 'mute').length >= 2);
    check('toggle button forwards down and up',
      JSON.stringify(presses().filter((p) => p.id === 'mute')) ===
        JSON.stringify([
          { type: 'press', id: 'mute', down: true },
          { type: 'press', id: 'mute', down: false },
        ]));

    /* --- TVVSM stops: back to grey, PI told --- */
    tvvsmMock.closeConnections();
    fs.unlinkSync(discoveryPath);
    await waitFor('disconnected again', () =>
      lastLabel('ctx-beep').includes('未接続'));
    check('TVVSM stop: grey + 未接続 again',
      lastLabel('ctx-beep').includes('<line') && lastLabel('ctx-beep').includes('未接続'), lastLabel('ctx-beep'));
    await waitFor('PI disconnected push', () =>
      sdMessages().filter((m) => m.event === 'sendToPropertyInspector')
        .some((m) => m.payload.connected === false));
    check('PI is told about disconnection', true);

    /* --- TVVSM restarts on a new port/token: auto reconnect --- */
    await tvvsmMock.close();
    tvvsmMock = createMockServer('tvvsm-2');
    await tvvsmMock.listen();
    fs.writeFileSync(discoveryPath, JSON.stringify({
      port: tvvsmMock.port, token: 'test-token-2', version: '0.64.20', pid: 7777,
    }));
    await waitFor('reconnect', () => tvvsmMock.connections.length >= 1);
    check('reconnects with the new token',
      tvvsmConn().url === '/?token=test-token-2', tvvsmConn().url);
    tvvsmMock.send(tvvsmConn(), {
      type: 'state', version: '0.64.20',
      buttons: [
        { id: 'beep', name: 'BEEP', colour: '#e03131', onCount: 0, total: 1, momentary: true },
        { id: 'mute', name: 'ミュート', colour: '#1971c2', onCount: 2, total: 2, momentary: false },
      ],
    });
    await waitFor('mute fully on', () => lastLabel('ctx-beep').includes('>ミュート<'));
    check('reconnect: full-on label without ◐, state 1',
      lastState('ctx-beep') === 1);

    /* --- willDisappear releases a held momentary button --- */
    appear('ctx-hold', { buttonId: 'beep' });
    await waitFor('hold key rendered', () => lastLabel('ctx-hold').includes('>BEEP<'));
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-hold', payload: {} });
    await waitFor('hold press down', () =>
      presses().filter((p) => p.id === 'beep' && p.down === true).length >= 1);
    sendSd({
      event: 'willDisappear', action: 'jp.tamifull.tvvsm.quick-button',
      context: 'ctx-hold', payload: { settings: { buttonId: 'beep' } },
    });
    await waitFor('hold released on willDisappear', () =>
      presses().filter((p) => p.id === 'beep' && p.down === false).length >= 1);
    check('willDisappear while held sends press up', true);

    /* --- shutdown releases held button and exits --- */
    sendSd({ event: 'keyDown', action: 'jp.tamifull.tvvsm.quick-button', context: 'ctx-beep2', payload: {} });
    await waitFor('second hold press down', () =>
      presses().filter((p) => p.id === 'beep' && p.down === true).length >= 2);
    const upsBefore = presses().filter((p) => p.id === 'beep' && p.down === false).length;
    sdMock.closeConnections(); // Stream Deck app goes away
    await waitFor('shutdown press up', () =>
      presses().filter((p) => p.id === 'beep' && p.down === false).length > upsBefore);
    check('Stream Deck disconnect releases held button', true);
    const exitCode = await Promise.race([
      pluginExit,
      sleep(4000).then(() => 'timeout'),
    ]);
    check('plugin exits after Stream Deck disconnect', exitCode === 0,
      'exit=' + exitCode);
  } catch (err) {
    check('integration flow completed', false, err.message);
    console.log('--- plugin log ---\n' + pluginLog);
    try { plugin.kill('SIGKILL'); } catch { /* already exited */ }
  } finally {
    await sdMock.close();
    await tvvsmMock.close();
    fs.rmSync(tmpDir, { recursive: true, force: true });
  }
}

(async () => {
  unitTests();
  await integrationTest();
  console.log('\n' + passed + ' passed, ' + failed + ' failed');
  process.exit(failed === 0 ? 0 : 1);
})().catch((err) => {
  console.error(err);
  process.exit(1);
});
