'use strict';
/*
 * Minimal RFC 6455 WebSocket *client* using only Node.js built-ins.
 *
 * Why not the official @elgato/streamdeck SDK / the `ws` package?
 * The registry was reachable when this was written (@elgato/streamdeck
 * 3.0.9, which itself depends on `ws`), but using it would require a
 * bundler step (rollup) before the plugin can be distributed, and the
 * shipped artefact would be an opaque bundle. This plugin only needs
 * JSON text messages over two localhost sockets (Stream Deck app and
 * TVVSM), so a small auditable client keeps the .streamDeckPlugin
 * reproducible offline, with zero node_modules, and the exact source
 * that runs is the source in the zip (AGPLv3). The Property Inspector
 * side needs hand-written WebSocket code either way.
 *
 * Supported: text/binary messages, fragmentation, ping->pong,
 * close handshake, 16/64-bit payload lengths, masked client frames.
 * Not supported: permessage-deflate (never offered), TLS (localhost only).
 */
const net = require('node:net');
const crypto = require('node:crypto');
const { EventEmitter } = require('node:events');

const GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11';
const OP = { CONTINUATION: 0x0, TEXT: 0x1, BINARY: 0x2, CLOSE: 0x8, PING: 0x9, PONG: 0xa };
const MAX_PAYLOAD = 16 * 1024 * 1024; // sanity cap; our JSON is tiny

function encodeFrame(payload, { opcode = OP.TEXT, mask = true, fin = true } = {}) {
  const data = Buffer.isBuffer(payload) ? payload : Buffer.from(String(payload), 'utf8');
  const len = data.length;
  let headerLen = 2;
  if (len >= 65536) headerLen += 8;
  else if (len >= 126) headerLen += 2;
  if (mask) headerLen += 4;
  const frame = Buffer.alloc(headerLen + len);
  frame[0] = (fin ? 0x80 : 0x00) | opcode;
  let offset = 2;
  const maskBit = mask ? 0x80 : 0x00;
  if (len < 126) {
    frame[1] = maskBit | len;
  } else if (len < 65536) {
    frame[1] = maskBit | 126;
    frame.writeUInt16BE(len, offset);
    offset += 2;
  } else {
    frame[1] = maskBit | 127;
    frame.writeBigUInt64BE(BigInt(len), offset);
    offset += 8;
  }
  if (mask) {
    const key = crypto.randomBytes(4);
    key.copy(frame, offset);
    offset += 4;
    for (let i = 0; i < len; i++) frame[offset + i] = data[i] ^ key[i & 3];
  } else {
    data.copy(frame, offset);
  }
  return frame;
}

/* Incremental frame parser. Emits complete (reassembled) messages and
 * control frames via callbacks: onMessage(buffer, isText), onPing(data),
 * onPong(data), onClose(code, reason), onError(err). */
class FrameParser {
  constructor(handlers) {
    this.handlers = handlers;
    this.buffer = Buffer.alloc(0);
    this.fragments = [];
    this.fragmentOpcode = null;
    this.fragmentBytes = 0;
    this.dead = false;
  }

  push(chunk) {
    if (this.dead) return;
    this.buffer = this.buffer.length ? Buffer.concat([this.buffer, chunk]) : chunk;
    for (;;) {
      const frame = this.tryParseFrame();
      if (!frame) return;
      if (this.dead) return;
      this.handleFrame(frame);
      if (this.dead) return;
    }
  }

  tryParseFrame() {
    const buf = this.buffer;
    if (buf.length < 2) return null;
    const fin = (buf[0] & 0x80) !== 0;
    const opcode = buf[0] & 0x0f;
    const masked = (buf[1] & 0x80) !== 0;
    let len = buf[1] & 0x7f;
    let offset = 2;
    if (len === 126) {
      if (buf.length < offset + 2) return null;
      len = buf.readUInt16BE(offset);
      offset += 2;
    } else if (len === 127) {
      if (buf.length < offset + 8) return null;
      const big = buf.readBigUInt64BE(offset);
      offset += 8;
      if (big > BigInt(MAX_PAYLOAD)) return this.fail(new Error('WebSocket frame too large'));
      len = Number(big);
    }
    if (len > MAX_PAYLOAD) return this.fail(new Error('WebSocket frame too large'));
    let maskKey = null;
    if (masked) {
      if (buf.length < offset + 4) return null;
      maskKey = buf.subarray(offset, offset + 4);
      offset += 4;
    }
    if (buf.length < offset + len) return null;
    let payload = buf.subarray(offset, offset + len);
    if (maskKey) {
      payload = Buffer.from(payload);
      for (let i = 0; i < payload.length; i++) payload[i] ^= maskKey[i & 3];
    } else {
      payload = Buffer.from(payload);
    }
    this.buffer = buf.subarray(offset + len);
    return { fin, opcode, payload };
  }

  fail(err) {
    this.dead = true;
    if (this.handlers.onError) this.handlers.onError(err);
    return null;
  }

  handleFrame({ fin, opcode, payload }) {
    switch (opcode) {
      case OP.PING:
        if (this.handlers.onPing) this.handlers.onPing(payload);
        return;
      case OP.PONG:
        if (this.handlers.onPong) this.handlers.onPong(payload);
        return;
      case OP.CLOSE: {
        const code = payload.length >= 2 ? payload.readUInt16BE(0) : 1005;
        const reason = payload.length > 2 ? payload.subarray(2).toString('utf8') : '';
        if (this.handlers.onClose) this.handlers.onClose(code, reason);
        return;
      }
      case OP.TEXT:
      case OP.BINARY:
        if (this.fragmentOpcode !== null) {
          this.fail(new Error('WebSocket: new message during fragmented message'));
          return;
        }
        if (fin) {
          if (this.handlers.onMessage) this.handlers.onMessage(payload, opcode === OP.TEXT);
        } else {
          this.fragmentOpcode = opcode;
          this.fragments = [payload];
          this.fragmentBytes = payload.length;
        }
        return;
      case OP.CONTINUATION: {
        if (this.fragmentOpcode === null) {
          this.fail(new Error('WebSocket: unexpected continuation frame'));
          return;
        }
        this.fragments.push(payload);
        this.fragmentBytes += payload.length;
        if (this.fragmentBytes > MAX_PAYLOAD) {
          this.fail(new Error('WebSocket message too large'));
          return;
        }
        if (fin) {
          const whole = Buffer.concat(this.fragments);
          const isText = this.fragmentOpcode === OP.TEXT;
          this.fragments = [];
          this.fragmentOpcode = null;
          this.fragmentBytes = 0;
          if (this.handlers.onMessage) this.handlers.onMessage(whole, isText);
        }
        return;
      }
      default:
        this.fail(new Error('WebSocket: unknown opcode ' + opcode));
    }
  }
}

class WebSocketClient extends EventEmitter {
  /* url: ws://host:port/path?query  (localhost use; no TLS) */
  constructor(url, { connectTimeoutMs = 3000 } = {}) {
    super();
    this.url = new URL(url);
    if (this.url.protocol !== 'ws:') throw new Error('only ws:// is supported: ' + this.url.protocol);
    this.connectTimeoutMs = connectTimeoutMs;
    this.socket = null;
    this.open = false;
    this.closed = false;
    this.closeSent = false;
    this.parser = new FrameParser({
      onMessage: (data, isText) => this.emit('message', isText ? data.toString('utf8') : data),
      onPing: (data) => this.sendFrame(data, OP.PONG),
      onPong: () => {},
      onClose: (code, reason) => {
        if (!this.closeSent) this.sendFrame(Buffer.alloc(0), OP.CLOSE);
        this.finishClose(code, reason);
      },
      onError: (err) => {
        this.emit('error', err);
        this.destroy();
      },
    });
  }

  connect() {
    const host = this.url.hostname;
    const port = Number(this.url.port || 80);
    const path = (this.url.pathname || '/') + this.url.search;
    const key = crypto.randomBytes(16).toString('base64');
    const expectedAccept = crypto.createHash('sha1').update(key + GUID).digest('base64');

    const socket = net.connect({ host, port });
    this.socket = socket;
    socket.setNoDelay(true);

    const timer = setTimeout(() => {
      this.emit('error', new Error('WebSocket connect timeout'));
      this.destroy();
    }, this.connectTimeoutMs);

    let handshakeBuffer = Buffer.alloc(0);
    let handshaken = false;

    socket.on('connect', () => {
      const lines = [
        'GET ' + path + ' HTTP/1.1',
        'Host: ' + host + ':' + port,
        'Upgrade: websocket',
        'Connection: Upgrade',
        'Sec-WebSocket-Key: ' + key,
        'Sec-WebSocket-Version: 13',
        '',
        '',
      ];
      socket.write(lines.join('\r\n'));
    });

    socket.on('data', (chunk) => {
      if (handshaken) {
        this.parser.push(chunk);
        return;
      }
      handshakeBuffer = Buffer.concat([handshakeBuffer, chunk]);
      const headerEnd = handshakeBuffer.indexOf('\r\n\r\n');
      if (headerEnd === -1) {
        if (handshakeBuffer.length > 16384) {
          clearTimeout(timer);
          this.emit('error', new Error('WebSocket handshake response too large'));
          this.destroy();
        }
        return;
      }
      const head = handshakeBuffer.subarray(0, headerEnd).toString('latin1');
      const rest = handshakeBuffer.subarray(headerEnd + 4);
      const statusLine = head.split('\r\n')[0] || '';
      const acceptMatch = /^sec-websocket-accept:\s*(.+)$/im.exec(head);
      if (!/^HTTP\/1\.1 101\b/.test(statusLine) || !acceptMatch || acceptMatch[1].trim() !== expectedAccept) {
        clearTimeout(timer);
        this.emit('error', new Error('WebSocket handshake rejected: ' + statusLine));
        this.destroy();
        return;
      }
      handshaken = true;
      clearTimeout(timer);
      this.open = true;
      this.emit('open');
      if (rest.length) this.parser.push(rest);
    });

    socket.on('error', (err) => {
      clearTimeout(timer);
      if (!this.closed) this.emit('error', err);
      this.finishClose(1006, 'socket error');
    });
    socket.on('close', () => {
      clearTimeout(timer);
      this.finishClose(1006, 'socket closed');
    });
    return this;
  }

  sendFrame(payload, opcode) {
    if (!this.socket || this.socket.destroyed) return false;
    try {
      this.socket.write(encodeFrame(payload, { opcode, mask: true }));
      return true;
    } catch {
      return false;
    }
  }

  send(text) {
    if (!this.open || this.closed) return false;
    return this.sendFrame(Buffer.from(String(text), 'utf8'), OP.TEXT);
  }

  close() {
    if (this.closed) return;
    if (this.open && !this.closeSent) {
      this.closeSent = true;
      const payload = Buffer.alloc(2);
      payload.writeUInt16BE(1000, 0);
      this.sendFrame(payload, OP.CLOSE);
    }
    // Give the peer a moment to answer, then drop the socket regardless.
    const socket = this.socket;
    if (socket && !socket.destroyed) {
      setTimeout(() => { try { socket.destroy(); } catch { /* already gone */ } }, 250).unref();
      try { socket.end(); } catch { /* already gone */ }
    }
    this.finishClose(1000, 'closed by client');
  }

  destroy() {
    if (this.socket && !this.socket.destroyed) {
      try { this.socket.destroy(); } catch { /* already gone */ }
    }
    this.finishClose(1006, 'destroyed');
  }

  finishClose(code, reason) {
    if (this.closed) return;
    this.closed = true;
    this.open = false;
    this.emit('close', code, reason);
  }
}

module.exports = { WebSocketClient, FrameParser, encodeFrame, OP };
