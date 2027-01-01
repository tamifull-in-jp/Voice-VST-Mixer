'use strict';
/*
 * TVVSM Stream Deck plugin (minimal prototype).
 *
 * One action: jp.tamifull.tvvsm.quick-button
 * Each key is assigned one TVVSM quick/PAD button (stable ID chosen in
 * the Property Inspector). Key title / state / image follow TVVSM's
 * state pushes; keyDown/keyUp are forwarded as press down/up, which
 * makes momentary (unlatch, e.g. BEEP) buttons exact and keeps FPS
 * keys (S/D etc.) out of the picture entirely.
 *
 * Zero dependencies: see lib/ws-client.js for why the official SDK
 * bundle is not used. Stream Deck launches this file with Node.js and
 * passes -port / -pluginUUID / -registerEvent / -info arguments.
 */
const { WebSocketClient } = require('../lib/ws-client');
const { TvvsmClient } = require('../lib/tvvsm-client');
const { keyImageDataUri, labelNeedsMarquee, estimateTextWidth, parseColour } = require('../lib/key-image');

const ACTION_UUID = 'jp.tamifull.tvvsm.quick-button';

function log(...args) {
  console.log('[TVVSM]', ...args);
}

function parseArgs(argv) {
  const args = {};
  for (let i = 0; i < argv.length; i++) {
    if (argv[i].startsWith('-') && i + 1 < argv.length) {
      args[argv[i].replace(/^-+/, '')] = argv[i + 1];
      i++;
    }
  }
  return args;
}

const args = parseArgs(process.argv.slice(2));
const sdPort = Number(args.port);
const pluginUUID = args.pluginUUID || 'jp.tamifull.tvvsm';
const registerEvent = args.registerEvent || 'registerPlugin';
if (!Number.isInteger(sdPort) || sdPort < 1 || sdPort > 65535) {
  console.error('[TVVSM] Missing/invalid -port argument; Stream Deck launches this plugin.');
  process.exit(1);
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

// context -> { settings: {buttonId, displayName}, pressedId, pressedMomentary, lastRender }
const contexts = new Map();
// Action contexts whose Property Inspector is currently open.
const piContexts = new Set();
// buttonId -> number of keys currently holding it (momentary refcount,
// so releasing one of two keys on the same BEEP button does not cut it).
const momentaryHolds = new Map();

const tvvsm = new TvvsmClient({ log });
let sd = null;
let shuttingDown = false;

function sendToStreamDeck(obj) {
  if (sd) sd.send(JSON.stringify(obj));
}

function settingsOf(entry) {
  const s = (entry && entry.settings) || {};
  return {
    buttonId: s.buttonId !== undefined && s.buttonId !== null && s.buttonId !== ''
      ? String(s.buttonId) : null,
    displayName: typeof s.displayName === 'string' && s.displayName.trim() !== ''
      ? s.displayName.trim() : null,
    customColour: typeof s.customColour === 'string' && s.customColour.trim() !== ''
      ? s.customColour.trim() : null,
  };
}

/* ------------------------------------------------------------------ */
/* Key rendering                                                       */
/* ------------------------------------------------------------------ */

function renderContext(context, imageOnly = false) {
  const entry = contexts.get(context);
  if (!entry) return;
  const { buttonId, displayName, customColour } = settingsOf(entry);
  const button = buttonId ? tvvsm.buttons.get(buttonId) : undefined;

  let title;
  let label;
  let sublabel = '';
  let state;
  let image;
  if (!tvvsm.connected) {
    // Grey + 未接続. Keep the assigned name visible when we have one.
    const name = displayName || (button && button.name) || null;
    label = name || 'TVVSM';
    sublabel = '未接続';
    title = '';
    state = 0;
    image = keyImageDataUri({ mode: 'disconnected', label, sublabel,
      marqueeOffset: entry.marqueeOffset || 0 });
  } else if (!buttonId || !button) {
    // Unassigned, or the button was deleted in TVVSM. Never silently
    // point at a different button.
    label = displayName || '未割り当て';
    title = '';
    state = 0;
    image = keyImageDataUri({ mode: 'unassigned', label,
      marqueeOffset: entry.marqueeOffset || 0 });
  } else {
    const mode = button.on ? 'on' : button.partial ? 'partial' : 'off';
    label = (displayName || button.name) + (button.partial ? ' ◐' : '');
    title = '';
    state = button.on || button.partial ? 1 : 0;
    image = keyImageDataUri({ colour: (customColour && parseColour(customColour)) ? customColour : button.colour, mode,
      momentary: button.momentary, label, marqueeOffset: entry.marqueeOffset || 0 });
  }

  entry.marqueeLabel = labelNeedsMarquee(label) ? label : null;
  const signature = state + '|' + title + '|' + image;
  if (entry.lastRender === signature) return; // avoid flooding Stream Deck
  entry.lastRender = signature;

  // TVVSM's real state is authoritative; the Stream Deck app also
  // auto-toggles 2-state actions on press, so always set it explicitly.
  // Title/image are set for both states so an auto-toggle can never
  // flash a stale look before the correction lands.
  if (!imageOnly) {
    sendToStreamDeck({ event: 'setState', context, payload: { state } });
  }
  for (const s of [0, 1]) {
    if (!imageOnly) {
      sendToStreamDeck({
        event: 'setTitle', context,
        payload: { title, target: 0, state: s },
      });
    }
    sendToStreamDeck({
      event: 'setImage', context,
      payload: { image, target: 0, state: s },
    });
  }
  updateMarqueeTimer();
}

let marqueeTimer = null;
function updateMarqueeTimer() {
  const needed = [...contexts.values()].some((e) => e.marqueeLabel);
  if (needed && !marqueeTimer) {
    marqueeTimer = setInterval(() => {
      for (const [context, entry] of contexts) {
        if (!entry.marqueeLabel) continue;
        const cycle = estimateTextWidth(entry.marqueeLabel, 30) + 42;
        entry.marqueeOffset = ((entry.marqueeOffset || 0) + 16) % cycle;
        renderContext(context, true);
      }
    }, 320);
    if (marqueeTimer.unref) marqueeTimer.unref();
  } else if (!needed && marqueeTimer) {
    clearInterval(marqueeTimer);
    marqueeTimer = null;
  }
}
function renderAll() {
  for (const context of contexts.keys()) renderContext(context);
  updateMarqueeTimer();
}

/* ------------------------------------------------------------------ */
/* Property Inspector sync                                             */
/* ------------------------------------------------------------------ */

let lastPiSignature = null;

function piPayload() {
  return {
    type: 'state',
    connected: tvvsm.connected,
    version: tvvsm.version,
    buttons: [...tvvsm.buttons.values()].map((b) => ({
      id: b.id, name: b.name, momentary: b.momentary,
    })),
  };
}

function pushToPropertyInspectors(force = false) {
  if (piContexts.size === 0) return;
  const payload = piPayload();
  // Only the list / connection matters to the PI; on/off flips must not
  // rebuild the dropdown while the user is interacting with it.
  const signature = JSON.stringify(payload);
  if (!force && signature === lastPiSignature) return;
  lastPiSignature = signature;
  for (const context of piContexts) {
    sendToStreamDeck({
      event: 'sendToPropertyInspector',
      action: ACTION_UUID,
      context,
      payload,
    });
  }
}

/* ------------------------------------------------------------------ */
/* Press handling                                                      */
/* ------------------------------------------------------------------ */

function pressDown(context) {
  const entry = contexts.get(context);
  if (!entry || entry.pressedId) return;
  const { buttonId } = settingsOf(entry);
  if (!tvvsm.connected || !buttonId) return;      // disconnected: do nothing
  const button = tvvsm.buttons.get(buttonId);
  if (!button) return;                             // deleted button: do nothing

  entry.pressedId = buttonId;
  entry.pressedMomentary = button.momentary;
  if (button.momentary) {
    const holds = (momentaryHolds.get(buttonId) || 0) + 1;
    momentaryHolds.set(buttonId, holds);
    if (holds > 1) return; // another key already holds it; TVVSM is already on
  }
  tvvsm.sendPress(buttonId, true);
}

function pressUp(context) {
  const entry = contexts.get(context);
  if (!entry || !entry.pressedId) return;
  const buttonId = entry.pressedId;
  const wasMomentary = entry.pressedMomentary;
  entry.pressedId = null;
  entry.pressedMomentary = false;

  if (wasMomentary) {
    const holds = Math.max(0, (momentaryHolds.get(buttonId) || 1) - 1);
    if (holds > 0) {
      momentaryHolds.set(buttonId, holds);
      return; // still held by another key
    }
    momentaryHolds.delete(buttonId);
  }
  tvvsm.sendPress(buttonId, false);
}

function releaseAllPresses() {
  for (const context of [...contexts.keys()]) pressUp(context);
  momentaryHolds.clear();
}

/* ------------------------------------------------------------------ */
/* Stream Deck events                                                  */
/* ------------------------------------------------------------------ */

function handleStreamDeckMessage(data) {
  if (typeof data !== 'string') return;
  let msg;
  try { msg = JSON.parse(data); } catch { return; }
  if (!msg || typeof msg.event !== 'string') return;
  const context = msg.context;

  switch (msg.event) {
    case 'willAppear': {
      if (msg.action !== ACTION_UUID || !context) return;
      if (contexts.has(context)) pressUp(context);
      contexts.set(context, {
        settings: (msg.payload && msg.payload.settings) || {},
        pressedId: null,
        pressedMomentary: false,
        lastRender: null,
      });
      renderContext(context);
      return;
    }
    case 'willDisappear': {
      if (!context) return;
      pressUp(context); // key removed / profile switched while held: release
      contexts.delete(context);
      piContexts.delete(context);
      updateMarqueeTimer();
      return;
    }
    case 'keyDown':
      if (context) pressDown(context);
      return;
    case 'keyUp':
      if (context) pressUp(context);
      // Correct any auto-toggle the app applied; TVVSM state wins.
      if (context) {
        const entry = contexts.get(context);
        if (entry) { entry.lastRender = null; renderContext(context); }
      }
      return;
    case 'didReceiveSettings': {
      const entry = context && contexts.get(context);
      if (!entry) return;
      entry.settings = (msg.payload && msg.payload.settings) || {};
      entry.marqueeOffset = 0;
      entry.lastRender = null;
      renderContext(context);
      return;
    }
    case 'propertyInspectorDidAppear':
      if (context) {
        piContexts.add(context);
        pushToPropertyInspectors(true);
      }
      return;
    case 'propertyInspectorDidDisappear':
      if (context) piContexts.delete(context);
      return;
    case 'sendToPlugin': {
      const payload = msg.payload || {};
      if (context) piContexts.add(context);
      if (payload.type === 'getState' || payload.type === 'refresh') {
        pushToPropertyInspectors(true);
      }
      return;
    }
    default:
      return; // deviceDidConnect, titleParametersDidChange, etc.
  }
}

/* ------------------------------------------------------------------ */
/* Wiring                                                              */
/* ------------------------------------------------------------------ */

tvvsm.on('state', () => {
  renderAll();
  pushToPropertyInspectors(false);
});
tvvsm.on('connection', (connected) => {
  if (!connected) {
    // The socket is gone, so press-up cannot be delivered. TVVSM must
    // release momentary buttons on heartbeat loss / disconnect; here
    // we just forget local holds so a later reconnect does not replay
    // a stale "down" or send a spurious "up".
    for (const entry of contexts.values()) {
      entry.pressedId = null;
      entry.pressedMomentary = false;
    }
    momentaryHolds.clear();
  }
  renderAll();
  pushToPropertyInspectors(false);
});

function shutdown(reason) {
  if (shuttingDown) return;
  shuttingDown = true;
  log('Shutting down: ' + reason);
  releaseAllPresses();   // never leave BEEP held
  if (marqueeTimer) { clearInterval(marqueeTimer); marqueeTimer = null; }
  tvvsm.stop();
  if (sd) sd.close();
  setTimeout(() => process.exit(0), 300).unref();
}

process.on('SIGTERM', () => shutdown('SIGTERM'));
process.on('SIGINT', () => shutdown('SIGINT'));

sd = new WebSocketClient('ws://127.0.0.1:' + sdPort + '/', { connectTimeoutMs: 5000 });
sd.on('open', () => {
  sendToStreamDeck({ event: registerEvent, uuid: pluginUUID });
  log('Registered with Stream Deck as ' + pluginUUID);
  tvvsm.start();
});
sd.on('message', handleStreamDeckMessage);
sd.on('error', (err) => log('Stream Deck socket error: ' + err.message));
sd.on('close', () => shutdown('Stream Deck connection closed'));
sd.connect();
