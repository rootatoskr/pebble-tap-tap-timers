var logic = require('./settings_logic');

var BASE64_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

// The page travels to the phone app inside a data URI, as in Spool, where this way is verified
// on the Samsung S26. The codec is written out because ``btoa`` is not available in every
// PebbleKit JS runtime.
function utf8ToBase64(string, alphabet) {
  var bytes = [];
  for (var i = 0; i < string.length; i++) {
    var code = string.charCodeAt(i);
    if (code >= 0xD800 && code <= 0xDBFF && i + 1 < string.length) {
      code = 0x10000 + ((code - 0xD800) << 10) + (string.charCodeAt(++i) - 0xDC00);
    }
    if (code < 0x80) {
      bytes.push(code);
    } else if (code < 0x800) {
      bytes.push(0xC0 | (code >> 6), 0x80 | (code & 63));
    } else if (code < 0x10000) {
      bytes.push(0xE0 | (code >> 12), 0x80 | ((code >> 6) & 63), 0x80 | (code & 63));
    } else {
      bytes.push(0xF0 | (code >> 18), 0x80 | ((code >> 12) & 63), 0x80 | ((code >> 6) & 63),
                 0x80 | (code & 63));
    }
  }
  var result = '';
  for (var j = 0; j < bytes.length; j += 3) {
    var a = bytes[j];
    var b = bytes[j + 1];
    var c = bytes[j + 2];
    result += alphabet.charAt(a >> 2) + alphabet.charAt(((a & 3) << 4) | (b >> 4)) +
      (j + 1 < bytes.length ? alphabet.charAt(((b & 15) << 2) | (c >> 6)) : '=') +
      (j + 2 < bytes.length ? alphabet.charAt(c & 63) : '=');
  }
  return result;
}

// Returns the preset in minutes, or null when the text is not a whole number in range. This
// function is copied into the page, so it must not use anything defined outside of it.
function parsePresetText(text, min, max) {
  var trimmed = String(text).replace(/^\s+|\s+$/g, '');
  if (!/^[0-9]+$/.test(trimmed)) {
    return null;
  }
  var value = Number(trimmed);
  return value >= min && value <= max ? value : null;
}

var STYLE = [
  ':root{color-scheme:light dark;--bg:#fff;--fg:#111;--muted:#666;--border:#bbb;',
  '--accent:#0a58ca;--danger:#b3261e;--danger-bg:#fdecea}',
  '@media(prefers-color-scheme:dark){:root{--bg:#121212;--fg:#eee;--muted:#aaa;',
  '--border:#555;--accent:#3d7fe0;--danger:#ff8a80;--danger-bg:#3a1c1c}}',
  'body{margin:0;padding:16px;background:var(--bg);color:var(--fg);',
  'font:16px/1.4 -apple-system,system-ui,sans-serif}',
  'h1{font-size:20px;margin:0 0 12px}',
  'h2{font-size:17px;margin:24px 0 4px}',
  'label{display:block;margin:12px 0 4px;color:var(--muted);font-size:14px}',
  'select,input[type=number]{display:block;width:100%;box-sizing:border-box;padding:10px;',
  'font:inherit;color:inherit;background:transparent;border:1px solid var(--border);border-radius:8px}',
  // The browser's focus outline hid the red border of a wrong preset while the field was being edited.
  'input.bad,input.bad:focus{border-color:var(--danger);outline:2px solid var(--danger)}',
  '.choice{display:flex;align-items:center;gap:8px;margin:12px 0;color:var(--fg);font-size:16px}',
  '.choice input{width:20px;height:20px;margin:0}',
  '.presets{display:grid;grid-template-columns:1fr 1fr;gap:8px}',
  '.hint{margin:4px 0 8px;color:var(--muted);font-size:14px}',
  '.message{margin:12px 0;padding:10px 12px;border-radius:8px;background:var(--danger-bg);',
  'color:var(--danger)}',
  'button{display:block;width:100%;margin-top:16px;padding:14px;font:inherit;',
  'font-weight:600;color:#fff;background:var(--accent);border:0;border-radius:8px}',
  'button:disabled{opacity:.4}'
].join('');

var STRINGS = {
  title: 'Tap Tap Timers',
  vibration: 'Vibration',
  alarmPattern: 'Alarm pattern',
  warnPattern: 'Warning pattern',
  warnLead: 'Warning before the end',
  ringLimit: 'Ring without reaction',
  quietVibe: 'Vibrate during Quiet Time',
  shakeDismiss: 'Shake to dismiss the alarm',
  general: 'General',
  idleExit: 'Exit when no timers',
  theme: 'Theme',
  presets: 'Presets, minutes',
  presetHint: 'Whole minutes from {0} to {1}.',
  presetBad: 'Preset {0}: enter whole minutes from {1} to {2}.',
  notLoaded: 'Watch settings not loaded yet. Save again to overwrite them with these values.',
  save: 'Save'
};

// Value lists for the selects, in the order of the watch's enums. An entry [value, label] sets the
// value explicitly, so a list can show its options in another order than the enum.
var OPTIONS = {
  alarmPattern: ['Short', 'Long', 'Double', 'Escalating'],
  warnPattern: ['Single pulse', 'Double pulse'],
  warnLead: ['Off', '30 seconds', '1 minute', '2 minutes'],
  ringLimit: ['15 seconds', '30 seconds', '1 minute', 'Until dismissed'],
  shakeDismiss: [[0, 'Off'], [2, 'One shake'], [1, 'Two shakes']],
  idleExit: [[1, 'Off'], [2, '1 min'], [0, '2 min'], [3, '5 min']],
  theme: [[0, 'Light'], [1, 'Dark']]
};

var BODY = [
  '<h1 data-t="title"></h1>',
  '<div id="not-loaded" class="message" data-t="notLoaded" hidden></div>',
  '<h2 data-t="vibration"></h2>',
  '<label for="alarmPattern" data-t="alarmPattern"></label><select id="alarmPattern"></select>',
  '<label for="warnPattern" data-t="warnPattern"></label><select id="warnPattern"></select>',
  '<label for="warnLead" data-t="warnLead"></label><select id="warnLead"></select>',
  '<label for="ringLimit" data-t="ringLimit"></label><select id="ringLimit"></select>',
  '<label class="choice"><input type="checkbox" id="quietVibe"><span data-t="quietVibe"></span></label>',
  '<label for="shakeDismiss" data-t="shakeDismiss"></label><select id="shakeDismiss"></select>',
  '<h2 data-t="general"></h2>',
  '<label for="idleExit" data-t="idleExit"></label><select id="idleExit"></select>',
  '<label for="theme" data-t="theme"></label><select id="theme"></select>',
  '<h2 data-t="presets"></h2>',
  '<div id="preset-hint" class="hint"></div>',
  '<div id="presets" class="presets"></div>',
  '<div id="preset-error" class="message" hidden></div>',
  '<button id="save" data-t="save"></button>'
].join('');

// Runs inside the page. ``state``, ``STRINGS``, ``OPTIONS``, ``LIMITS`` and ``parsePresetText``
// are defined before it.
function pageMain() {
  function t(key, a, b, c) {
    return STRINGS[key].replace('{0}', a).replace('{1}', b).replace('{2}', c);
  }

  Array.prototype.forEach.call(document.querySelectorAll('[data-t]'), function(element) {
    element.textContent = STRINGS[element.getAttribute('data-t')];
  });

  var settings = JSON.parse(JSON.stringify(state.settings));
  var notLoaded = document.getElementById('not-loaded');
  var presetError = document.getElementById('preset-error');
  var save = document.getElementById('save');
  var inputs = [];
  var warned = false;

  Object.keys(OPTIONS).forEach(function(name) {
    var select = document.getElementById(name);
    OPTIONS[name].forEach(function(entry, index) {
      var option = document.createElement('option');
      option.value = String(Array.isArray(entry) ? entry[0] : index);
      option.textContent = Array.isArray(entry) ? entry[1] : entry;
      select.appendChild(option);
    });
    select.value = String(settings[name]);
    select.addEventListener('change', function() {
      settings[name] = Number(select.value);
    });
  });

  ['quietVibe'].forEach(function(name) {
    var box = document.getElementById(name);
    box.checked = settings[name] === 1;
    box.addEventListener('change', function() {
      settings[name] = box.checked ? 1 : 0;
    });
  });

  document.getElementById('preset-hint').textContent = t('presetHint', LIMITS.min, LIMITS.max);
  var presets = document.getElementById('presets');
  settings.presets.forEach(function(value, index) {
    var input = document.createElement('input');
    input.type = 'number';
    input.min = String(LIMITS.min);
    input.max = String(LIMITS.max);
    input.step = '1';
    input.inputMode = 'numeric';
    input.value = String(value);
    input.addEventListener('input', validate);
    inputs.push(input);
    presets.appendChild(input);
  });

  // Marks wrong presets and blocks Save until all eight are whole minutes in range.
  function validate() {
    var firstBad = -1;
    inputs.forEach(function(input, index) {
      var value = parsePresetText(input.value, LIMITS.min, LIMITS.max);
      input.className = value === null ? 'bad' : '';
      if (value === null && firstBad < 0) {
        firstBad = index;
      } else if (value !== null) {
        settings.presets[index] = value;
      }
    });
    presetError.hidden = firstBad < 0;
    presetError.textContent = firstBad < 0 ? '' : t('presetBad', firstBad + 1, LIMITS.min, LIMITS.max);
    save.disabled = firstBad >= 0;
  }

  function finish() {
    // The emulator passes the address to return to, the phone app uses a fixed one.
    var match = location.search.match(/[?&]return_to=([^&]*)/);
    var target = match ? decodeURIComponent(match[1]) : 'pebblejs://close#';
    location.href = target + encodeURIComponent(JSON.stringify(settings));
  }

  // Without the watch's settings the page shows defaults, which may differ from the watch, so the
  // first tap only warns and the second one sends.
  save.addEventListener('click', function() {
    if (!state.loaded && !warned) {
      warned = true;
      notLoaded.hidden = false;
      notLoaded.scrollIntoView();
      return;
    }
    finish();
  });

  validate();
}

// ``state``: ``settings`` (stored on the phone, or the defaults) and ``loaded`` (whether the
// settings came from the watch).
function buildUrl(state) {
  // "<" must not appear in the inline script, and U+2028/U+2029 break string literals.
  var stateJson = JSON.stringify(state).replace(/</g, '\\u003c')
    .replace(/\u2028/g, '\\u2028').replace(/\u2029/g, '\\u2029');
  var html = '<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<title>Tap Tap Timers</title><style>' + STYLE + '</style></head><body>' + BODY +
    '<script>var state=' + stateJson + ';' +
    'var STRINGS=' + JSON.stringify(STRINGS) + ';' +
    'var OPTIONS=' + JSON.stringify(OPTIONS) + ';' +
    'var LIMITS=' + JSON.stringify({min: logic.PRESET_MIN, max: logic.PRESET_MAX}) + ';' +
    'var parsePresetText=' + parsePresetText.toString() + ';' +
    '(' + pageMain.toString() + ')();</script></body></html>';
  return 'data:text/html;charset=utf-8;base64,' + utf8ToBase64(html, BASE64_ALPHABET);
}

module.exports = {
  STRINGS: STRINGS,
  OPTIONS: OPTIONS,
  parsePresetText: parsePresetText,
  buildUrl: buildUrl
};
