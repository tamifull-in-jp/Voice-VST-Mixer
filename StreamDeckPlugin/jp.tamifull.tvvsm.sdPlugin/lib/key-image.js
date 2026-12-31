'use strict';
/*
 * Dynamic key images. Stream Deck accepts an SVG data URI in setImage,
 * which lets the key background follow the TVVSM button colour and the
 * on / partial / off / disconnected state without shipping PNGs for
 * every colour. The button name itself is shown via setTitle, so no
 * user text is embedded in the SVG.
 */

const DEFAULT_COLOUR = { r: 14, g: 116, b: 144 }; // teal, close to the TVVSM icon

function clampByte(n) {
  return Math.max(0, Math.min(255, Math.round(n)));
}

/* Accepts "#rgb", "#rrggbb", "#rrggbbaa", "rgb(r,g,b)", 0xRRGGBB, or
 * a small set of colour names. Returns {r,g,b} or null. */
function parseColour(input) {
  if (input === undefined || input === null) return null;
  if (typeof input === 'number' && Number.isFinite(input)) {
    const v = Math.trunc(input);
    return { r: (v >> 16) & 0xff, g: (v >> 8) & 0xff, b: v & 0xff };
  }
  const text = String(input).trim().toLowerCase();
  let m = /^#([0-9a-f]{3})$/.exec(text);
  if (m) {
    return {
      r: parseInt(m[1][0] + m[1][0], 16),
      g: parseInt(m[1][1] + m[1][1], 16),
      b: parseInt(m[1][2] + m[1][2], 16),
    };
  }
  m = /^#([0-9a-f]{6})([0-9a-f]{2})?$/.exec(text);
  if (m) {
    return {
      r: parseInt(m[1].slice(0, 2), 16),
      g: parseInt(m[1].slice(2, 4), 16),
      b: parseInt(m[1].slice(4, 6), 16),
    };
  }
  m = /^rgba?\(\s*(\d{1,3})\s*,\s*(\d{1,3})\s*,\s*(\d{1,3})/.exec(text);
  if (m) return { r: clampByte(+m[1]), g: clampByte(+m[2]), b: clampByte(+m[3]) };
  const named = {
    red: '#e03131', orange: '#e8590c', amber: '#f08c00', yellow: '#e6c200',
    green: '#2f9e44', teal: '#0c8599', cyan: '#1098ad', blue: '#1971c2',
    purple: '#7048e8', magenta: '#c2255c', pink: '#d6336c', white: '#e9ecef',
    gray: '#868e96', grey: '#868e96', black: '#212529',
  };
  if (named[text]) return parseColour(named[text]);
  return null;
}

function mix(a, b, t) {
  return {
    r: clampByte(a.r + (b.r - a.r) * t),
    g: clampByte(a.g + (b.g - a.g) * t),
    b: clampByte(a.b + (b.b - a.b) * t),
  };
}

function css(c, alpha) {
  if (alpha === undefined) return 'rgb(' + c.r + ',' + c.g + ',' + c.b + ')';
  return 'rgba(' + c.r + ',' + c.g + ',' + c.b + ',' + alpha + ')';
}

const DARK = { r: 10, g: 16, b: 28 };
const WHITE = { r: 255, g: 255, b: 255 };
const GREY = { r: 90, g: 96, b: 106 };

/*
 * mode: 'on' | 'partial' | 'off' | 'disconnected' | 'unassigned'
 * Returns a data:image/svg+xml;base64 URI (144x144, i.e. @2x key size).
 */
function keyImageDataUri({ colour, mode = 'off', momentary = false } = {}) {
  const base = parseColour(colour) || DEFAULT_COLOUR;
  let top;
  let bottom;
  let border;
  let dot;        // indicator dot fill, or null for hollow
  let extra = '';

  if (mode === 'on') {
    top = mix(base, WHITE, 0.25);
    bottom = base;
    border = mix(base, WHITE, 0.65);
    dot = WHITE;
  } else if (mode === 'partial') {
    top = mix(base, DARK, 0.25);
    bottom = mix(base, DARK, 0.55);
    border = mix(base, WHITE, 0.35);
    dot = mix(base, WHITE, 0.5);
    // Right half brighter: "some targets on, some off".
    extra += '<rect x="72" y="4" width="68" height="136" rx="16" fill="' +
      css(mix(base, WHITE, 0.15), 0.55) + '"/>';
  } else if (mode === 'disconnected') {
    top = mix(GREY, DARK, 0.55);
    bottom = mix(GREY, DARK, 0.8);
    border = mix(GREY, DARK, 0.2);
    dot = null;
    extra += '<line x1="26" y1="118" x2="118" y2="26" stroke="' +
      css(mix(GREY, WHITE, 0.25), 0.8) + '" stroke-width="10" stroke-linecap="round"/>';
  } else if (mode === 'unassigned') {
    top = { r: 32, g: 42, b: 60 };
    bottom = { r: 16, g: 22, b: 36 };
    border = { r: 70, g: 86, b: 112 };
    dot = null;
    extra += '<text x="72" y="92" font-family="sans-serif" font-size="64" ' +
      'font-weight="bold" fill="rgba(200,212,230,0.85)" text-anchor="middle">?</text>';
  } else { // off
    top = mix(base, DARK, 0.62);
    bottom = mix(base, DARK, 0.82);
    border = mix(base, DARK, 0.35);
    dot = null;
  }

  // Momentary (unlatch) buttons get two small bars at the top, like a
  // "hold" mark, so they can be told apart from toggle buttons.
  const holdMark = momentary && mode !== 'disconnected' && mode !== 'unassigned'
    ? '<rect x="52" y="12" width="10" height="22" rx="5" fill="rgba(255,255,255,0.75)"/>' +
      '<rect x="82" y="12" width="10" height="22" rx="5" fill="rgba(255,255,255,0.75)"/>'
    : '';

  const dotSvg = dot
    ? '<circle cx="72" cy="122" r="9" fill="' + css(dot) + '"/>'
    : '<circle cx="72" cy="122" r="8" fill="none" stroke="rgba(255,255,255,0.45)" stroke-width="3"/>';

  const svg =
    '<svg xmlns="http://www.w3.org/2000/svg" width="144" height="144" viewBox="0 0 144 144">' +
    '<defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1">' +
    '<stop offset="0" stop-color="' + css(top) + '"/>' +
    '<stop offset="1" stop-color="' + css(bottom) + '"/>' +
    '</linearGradient></defs>' +
    '<rect x="2" y="2" width="140" height="140" rx="18" fill="url(#g)" ' +
    'stroke="' + css(border) + '" stroke-width="4"/>' +
    extra + holdMark + dotSvg +
    '</svg>';

  return 'data:image/svg+xml;base64,' + Buffer.from(svg, 'utf8').toString('base64');
}

module.exports = { parseColour, keyImageDataUri, DEFAULT_COLOUR };
