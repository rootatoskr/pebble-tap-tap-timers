var assert = require('node:assert');
var Module = require('node:module');
var path = require('node:path');
var test = require('node:test');

var logic = require('../src/pkjs/settings_logic');

var KEYS = {
  PRESETS: 10000,
  ALARM_PATTERN: 10008,
  WARN_PATTERN: 10009,
  WARN_LEAD: 10010,
  RING_LIMIT: 10011,
  QUIET_VIBE: 10012,
  SHAKE_DISMISS: 10013,
  REQUEST_SETTINGS: 10014,
  IDLE_EXIT: 10015,
  THEME: 10016
};

// ``message_keys`` exists only inside the Pebble build; here it resolves to the numbers above.
var FAKE_KEYS_PATH = path.join(__dirname, 'message_keys.fake');
require.cache[FAKE_KEYS_PATH] = {id: FAKE_KEYS_PATH, filename: FAKE_KEYS_PATH, loaded: true, exports: KEYS};
var originalResolve = Module._resolveFilename;
Module._resolveFilename = function(request) {
  if (request === 'message_keys') {
    return FAKE_KEYS_PATH;
  }
  return originalResolve.apply(this, arguments);
};

function fakeStorage() {
  var values = {};
  return {
    values: values,
    getItem: function(key) {
      return Object.prototype.hasOwnProperty.call(values, key) ? values[key] : null;
    },
    setItem: function(key, value) {
      values[key] = String(value);
    },
    removeItem: function(key) {
      delete values[key];
    }
  };
}

// Loads ``index.js`` afresh with a stand-in for the Pebble runtime. Every message sent waits in
// ``sent`` until the test acknowledges or rejects it. Timers run only when the test calls them.
function loadApp() {
  var pebble = {
    handlers: {},
    sent: [],
    opened: [],
    timers: [],
    addEventListener: function(name, handler) {
      this.handlers[name] = handler;
    },
    sendAppMessage: function(message, onSuccess, onFailure) {
      this.sent.push({message: message, ack: onSuccess, nack: onFailure});
    },
    openURL: function(url) {
      this.opened.push(url);
    }
  };
  global.Pebble = pebble;
  global.localStorage = fakeStorage();
  global.console = {log: function() {}};
  global.setTimeout = function(fn, ms) {
    pebble.timers.push({fn: fn, ms: ms});
  };
  delete require.cache[require.resolve('../src/pkjs/index')];
  require('../src/pkjs/index');
  return pebble;
}

function watchPayload(settings) {
  var payload = {};
  logic.FIELDS.forEach(function(field) {
    payload[String(KEYS[field.key])] = settings[field.name];
  });
  settings.presets.forEach(function(value, i) {
    payload[String(KEYS.PRESETS + i)] = value;
  });
  return payload;
}

function pageState(url) {
  var html = Buffer.from(url.slice(url.indexOf(',') + 1), 'base64').toString('utf8');
  var start = html.indexOf('var state=') + 10;
  return JSON.parse(html.slice(start, html.indexOf(';var STRINGS=')));
}

test('ready asks the watch for its settings', function() {
  var pebble = loadApp();
  pebble.handlers.ready();
  assert.strictEqual(pebble.sent.length, 1);
  assert.deepStrictEqual(pebble.sent[0].message, {'10014': 1});
  assert.strictEqual(localStorage.getItem('storageVersion'), '1');
});

test('the watch answer is stored and the page opens with it', function() {
  var pebble = loadApp();
  var s = logic.defaults();
  s.presets[0] = 2;
  pebble.handlers.appmessage({payload: watchPayload(s)});
  assert.deepStrictEqual(logic.readStored(localStorage), s);
  pebble.handlers.showConfiguration();
  assert.deepStrictEqual(pageState(pebble.opened[0]), {settings: s, loaded: true});
});

test('without an answer the page opens with defaults and loaded false', function() {
  var pebble = loadApp();
  pebble.handlers.showConfiguration();
  assert.deepStrictEqual(pageState(pebble.opened[0]), {settings: logic.defaults(), loaded: false});
});

test('a partial answer does not replace the stored settings', function() {
  var pebble = loadApp();
  var payload = watchPayload(logic.defaults());
  delete payload['10003'];
  pebble.handlers.appmessage({payload: payload});
  assert.strictEqual(localStorage.getItem('settings'), null);
});

test('saving sends only the changed fields', function() {
  var pebble = loadApp();
  pebble.handlers.appmessage({payload: watchPayload(logic.defaults())});
  var s = logic.defaults();
  s.warnLead = 3;
  s.presets[5] = 40;
  pebble.handlers.webviewclosed({response: JSON.stringify(s)});
  assert.strictEqual(pebble.sent.length, 1);
  assert.deepStrictEqual(pebble.sent[0].message, {'10010': 3, '10005': 40});
});

test('saving without the watch settings sends every field', function() {
  var pebble = loadApp();
  pebble.handlers.webviewclosed({response: encodeURIComponent(JSON.stringify(logic.defaults()))});
  assert.strictEqual(Object.keys(pebble.sent[0].message).length, 16);
});

test('nothing is sent when nothing changed or the page was closed', function() {
  var pebble = loadApp();
  pebble.handlers.appmessage({payload: watchPayload(logic.defaults())});
  pebble.handlers.webviewclosed({response: JSON.stringify(logic.defaults())});
  pebble.handlers.webviewclosed({response: ''});
  pebble.handlers.webviewclosed({});
  assert.strictEqual(pebble.sent.length, 0);
});

test('a failed send is retried after 1 s, at most 3 attempts', function() {
  var pebble = loadApp();
  pebble.handlers.ready();
  pebble.sent[0].nack();
  assert.strictEqual(pebble.timers.length, 1);
  assert.strictEqual(pebble.timers[0].ms, 1000);
  pebble.timers[0].fn();
  assert.strictEqual(pebble.sent.length, 2);
  pebble.sent[1].nack();
  pebble.timers[1].fn();
  assert.strictEqual(pebble.sent.length, 3);
  pebble.sent[2].nack();
  assert.strictEqual(pebble.timers.length, 2);
  assert.strictEqual(pebble.sent.length, 3);
});

test('one transfer at a time; later saves wait and are merged', function() {
  var pebble = loadApp();
  pebble.handlers.appmessage({payload: watchPayload(logic.defaults())});
  pebble.handlers.ready();
  var first = logic.defaults();
  first.alarmPattern = 0;
  pebble.handlers.webviewclosed({response: JSON.stringify(first)});
  var second = logic.defaults();
  second.alarmPattern = 1;
  second.quietVibe = 1;
  pebble.handlers.webviewclosed({response: JSON.stringify(second)});
  assert.strictEqual(pebble.sent.length, 1);
  pebble.sent[0].ack();
  assert.strictEqual(pebble.sent.length, 2);
  assert.deepStrictEqual(pebble.sent[1].message, {'10008': 1, '10012': 1});
  pebble.sent[1].ack();
  assert.strictEqual(pebble.sent.length, 2);
});

test('after giving up the next waiting message still goes', function() {
  var pebble = loadApp();
  pebble.handlers.ready();
  pebble.handlers.webviewclosed({response: JSON.stringify(logic.defaults())});
  pebble.sent[0].nack();
  pebble.timers[0].fn();
  pebble.sent[1].nack();
  pebble.timers[1].fn();
  pebble.sent[2].nack();
  assert.strictEqual(pebble.sent.length, 4);
  assert.strictEqual(Object.keys(pebble.sent[3].message).length, 16);
});
