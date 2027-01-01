'use strict';
/*
 * TVVSM side of the fixed integration contract:
 *
 *   Discovery file : %APPDATA%/LatencyProbe/streamdeck.json
 *                    { "port": <number>, "token": <string>,
 *                      "version": <string>, "pid": <number> }
 *   Connect        : ws://127.0.0.1:<port>/?token=<token>
 *   TVVSM -> plugin: { "type": "state", "version": <string>,
 *                      "buttons": [ { "id", "name", "colour",
 *                                     "onCount", "total", "momentary" } ] }
 *   plugin -> TVVSM: { "type": "press", "id": <id>, "down": true|false }
 *                    { "type": "heartbeat" }
 *
 * The token is never logged. Discovery is polled (1s) instead of
 * fs.watch because the file is replaced on every TVVSM start and
 * watch semantics for replaced files are unreliable on Windows.
 */
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { EventEmitter } = require('node:events');
const { WebSocketClient } = require('./ws-client');

function defaultDiscoveryPath() {
  if (process.env.TVVSM_STREAMDECK_JSON) return process.env.TVVSM_STREAMDECK_JSON;
  const appData = process.env.APPDATA || path.join(os.homedir(), 'AppData', 'Roaming');
  return path.join(appData, 'LatencyProbe', 'streamdeck.json');
}

function normaliseButtons(raw) {
  const buttons = new Map();
  if (!Array.isArray(raw)) return buttons;
  for (const entry of raw) {
    if (!entry || entry.id === undefined || entry.id === null) continue;
    const id = String(entry.id);
    const onCount = Number.isFinite(Number(entry.onCount)) ? Number(entry.onCount) : 0;
    const total = Number.isFinite(Number(entry.total)) ? Number(entry.total) : 0;
    buttons.set(id, {
      id,
      name: entry.name !== undefined && entry.name !== null ? String(entry.name) : id,
      colour: entry.colour !== undefined ? entry.colour : entry.color,
      onCount,
      total,
      momentary: entry.momentary === true,
      // Derived display state: fully on / partially on / off.
      on: total > 0 ? onCount >= total : onCount > 0,
      partial: total > 0 && onCount > 0 && onCount < total,
    });
  }
  return buttons;
}

class TvvsmClient extends EventEmitter {
  constructor({
    discoveryPath = defaultDiscoveryPath(),
    pollMs = 1000,
    heartbeatMs = 500,
    log = () => {},
  } = {}) {
    super();
    this.discoveryPath = discoveryPath;
    this.pollMs = pollMs;
    this.heartbeatMs = heartbeatMs;
    this.log = log;

    this.connected = false;
    this.version = null;      // from state message, falling back to discovery file
    this.buttons = new Map(); // cleared on endpoint change until first state
    this.ws = null;
    this.discovery = null;    // {port, token, version, pid}
    this.signature = null;    // port|token|pid of the current attempt/target
    this.pollTimer = null;
    this.heartbeatTimer = null;
    this.retryTimer = null;
    this.retryDelayMs = 500;
    this.stopped = false;
  }

  start() {
    this.stopped = false;
    this.poll();
    this.pollTimer = setInterval(() => this.poll(), this.pollMs);
  }

  stop() {
    this.stopped = true;
    if (this.pollTimer) clearInterval(this.pollTimer);
    if (this.retryTimer) clearTimeout(this.retryTimer);
    this.stopHeartbeat();
    if (this.ws) this.ws.close();
    this.ws = null;
    this.setConnected(false);
  }

  readDiscovery() {
    let text;
    try {
      text = fs.readFileSync(this.discoveryPath, 'utf8');
    } catch {
      return null; // TVVSM not running / integration disabled
    }
    let parsed;
    try {
      parsed = JSON.parse(text);
    } catch {
      return null; // partially written file; next poll will retry
    }
    const port = Number(parsed && parsed.port);
    const token = parsed && parsed.token !== undefined && parsed.token !== null
      ? String(parsed.token) : '';
    if (!Number.isInteger(port) || port < 1 || port > 65535 || token.length === 0) return null;
    return {
      port,
      token,
      version: parsed.version !== undefined && parsed.version !== null ? String(parsed.version) : null,
      pid: Number.isFinite(Number(parsed.pid)) ? Number(parsed.pid) : null,
    };
  }

  poll() {
    if (this.stopped) return;
    const discovery = this.readDiscovery();
    const signature = discovery
      ? discovery.port + '|' + discovery.token + '|' + discovery.pid
      : null;

    if (signature !== this.signature) {
      // TVVSM started / restarted / stopped: drop any old socket and
      // connect to the new endpoint immediately.
      this.signature = signature;
      this.discovery = discovery;
      this.retryDelayMs = 500;
      if (this.retryTimer) { clearTimeout(this.retryTimer); this.retryTimer = null; }
      if (this.ws) { const old = this.ws; this.ws = null; old.close(); }
      this.setConnected(false);
      this.buttons = new Map();
      this.version = discovery ? discovery.version : null;
      if (discovery) {
        this.connect();
      } else {
        this.version = null;
        this.emit('state'); // let the UI fall back to the disconnected look
      }
      return;
    }

    // Same endpoint, but the socket dropped (e.g. TVVSM crashed without
    // removing the file): retry with backoff, driven by the retry timer.
    if (discovery && !this.ws && !this.retryTimer) this.scheduleRetry();
  }

  scheduleRetry() {
    if (this.stopped || this.retryTimer) return;
    const delay = this.retryDelayMs;
    this.retryDelayMs = Math.min(this.retryDelayMs * 2, 5000);
    this.retryTimer = setTimeout(() => {
      this.retryTimer = null;
      if (!this.stopped && this.discovery && !this.ws) this.connect();
    }, delay);
    if (this.retryTimer.unref) this.retryTimer.unref();
  }

  connect() {
    if (this.stopped || !this.discovery || this.ws) return;
    const { port, token } = this.discovery;
    const url = 'ws://127.0.0.1:' + port + '/?token=' + encodeURIComponent(token);
    let ws;
    try {
      ws = new WebSocketClient(url, { connectTimeoutMs: 3000 });
    } catch (err) {
      this.log('TVVSM connect setup failed: ' + err.message);
      this.scheduleRetry();
      return;
    }
    this.ws = ws;

    ws.on('open', () => {
      if (this.ws !== ws) return;
      this.retryDelayMs = 500;
      this.startHeartbeat();
      this.log('Connected to TVVSM (127.0.0.1:' + port + ')');
      this.emit('state');
    });

    ws.on('message', (data) => {
      if (this.ws !== ws || typeof data !== 'string') return;
      let msg;
      try { msg = JSON.parse(data); } catch { return; }
      if (!msg || msg.type !== 'state') return;
      if (msg.version !== undefined && msg.version !== null) this.version = String(msg.version);
      this.buttons = normaliseButtons(msg.buttons);
      this.setConnected(true);
      this.emit('state');
    });

    ws.on('error', (err) => {
      // Expected while TVVSM is starting/stopping; keep it quiet.
      this.log('TVVSM socket error: ' + err.message);
    });

    ws.on('close', () => {
      if (this.ws !== ws) return;
      this.ws = null;
      this.stopHeartbeat();
      const wasConnected = this.connected;
      this.setConnected(false);
      if (wasConnected) this.log('Disconnected from TVVSM');
      this.emit('state');
      // If the discovery file still points here, poll()/retry will
      // reconnect; if TVVSM removed it, poll() clears the signature.
      if (this.discovery) this.scheduleRetry();
    });

    ws.connect();
  }

  setConnected(value) {
    if (this.connected === value) return;
    this.connected = value;
    this.emit('connection', value);
  }

  startHeartbeat() {
    this.stopHeartbeat();
    // Also serves as the momentary (unlatch) survival signal: TVVSM
    // releases held buttons when heartbeats stop, so a crashed plugin
    // or Stream Deck app can never leave BEEP sounding.
    this.heartbeatTimer = setInterval(() => this.send({ type: 'heartbeat' }), this.heartbeatMs);
    if (this.heartbeatTimer.unref) this.heartbeatTimer.unref();
  }

  stopHeartbeat() {
    if (this.heartbeatTimer) clearInterval(this.heartbeatTimer);
    this.heartbeatTimer = null;
  }

  send(obj) {
    if (!this.ws || !this.connected) return false;
    return this.ws.send(JSON.stringify(obj));
  }

  sendPress(id, down) {
    return this.send({ type: 'press', id: String(id), down: down === true });
  }
}

module.exports = { TvvsmClient, defaultDiscoveryPath, normaliseButtons };
