var assert = require('node:assert');
var test = require('node:test');

var logic = require('../src/pkjs/settings_logic');

// The numbers the build gave the keys (build/js/message_keys.json).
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

function fakeStorage(initial) {
  var values = Object.assign({}, initial);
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

function watchPayload(settings, named) {
  var payload = {};
  logic.FIELDS.forEach(function(field) {
    payload[named ? field.key : String(KEYS[field.key])] = settings[field.name];
  });
  settings.presets.forEach(function(value, i) {
    payload[named && i === 0 ? 'PRESETS' : String(KEYS.PRESETS + i)] = value;
  });
  return payload;
}

test('defaults match the watch defaults', function() {
  assert.deepStrictEqual(logic.defaults(), {
    presets: [1, 3, 5, 10, 15, 25, 30, 60],
    alarmPattern: 2,
    warnPattern: 0,
    warnLead: 2,
    ringLimit: 2,
    quietVibe: 0,
    shakeDismiss: 1,
    idleExit: 0,
    theme: 0
  });
  assert.ok(logic.isValid(logic.defaults()));
});

test('isValid checks every field and preset', function() {
  var bad = [
    function(s) { s.alarmPattern = 4; },
    function(s) { s.warnPattern = -1; },
    function(s) { s.warnLead = 1.5; },
    function(s) { s.ringLimit = '2'; },
    function(s) { s.quietVibe = true; },
    function(s) { delete s.shakeDismiss; },
    function(s) { s.shakeDismiss = 3; },
    function(s) { s.idleExit = 4; },
    function(s) { s.idleExit = -1; },
    function(s) { s.theme = 2; },
    function(s) { s.presets[0] = 0; },
    function(s) { s.presets[7] = 1440; },
    function(s) { s.presets.push(5); },
    function(s) { s.presets = 'x'; }
  ];
  bad.forEach(function(change) {
    var s = logic.defaults();
    change(s);
    assert.strictEqual(logic.isValid(s), false);
  });
  assert.strictEqual(logic.isValid(null), false);
  var one = logic.defaults();
  one.shakeDismiss = 2;
  assert.ok(logic.isValid(one));
  var off = logic.defaults();
  off.shakeDismiss = 0;
  assert.ok(logic.isValid(off));
  var edge = logic.defaults();
  edge.presets[0] = 1;
  edge.presets[1] = 1439;
  assert.ok(logic.isValid(edge));
});

test('changedMessage sends only the changed fields', function() {
  var before = logic.defaults();
  var after = logic.defaults();
  after.alarmPattern = 3;
  after.presets[7] = 90;
  assert.deepStrictEqual(logic.changedMessage(before, after, KEYS), {'10008': 3, '10007': 90});
  assert.deepStrictEqual(logic.changedMessage(before, logic.defaults(), KEYS), {});
});

test('changedMessage sends everything when the watch settings are unknown', function() {
  var message = logic.changedMessage(null, logic.defaults(), KEYS);
  assert.strictEqual(Object.keys(message).length, 16);
  assert.strictEqual(message['10000'], 1);
  assert.strictEqual(message['10013'], 1);
});

test('fromPayload reads numbered and named keys', function() {
  var s = logic.defaults();
  s.presets[3] = 42;
  s.ringLimit = 3;
  assert.deepStrictEqual(logic.fromPayload(watchPayload(s, false), KEYS), s);
  assert.deepStrictEqual(logic.fromPayload(watchPayload(s, true), KEYS), s);
});

test('fromPayload rejects a partial or invalid answer', function() {
  var payload = watchPayload(logic.defaults(), false);
  delete payload['10005'];
  assert.strictEqual(logic.fromPayload(payload, KEYS), null);
  var wrong = watchPayload(logic.defaults(), false);
  wrong['10008'] = 9;
  assert.strictEqual(logic.fromPayload(wrong, KEYS), null);
  assert.strictEqual(logic.fromPayload({'10014': 1}, KEYS), null);
  assert.strictEqual(logic.fromPayload(null, KEYS), null);
});

test('store and readStored keep only the known fields', function() {
  var storage = fakeStorage();
  var s = logic.defaults();
  s.extra = 'x';
  logic.store(storage, s);
  assert.deepStrictEqual(logic.readStored(storage), logic.defaults());
  assert.strictEqual(logic.readStored(fakeStorage()), null);
  assert.strictEqual(logic.readStored(fakeStorage({settings: '{broken'})), null);
});

test('idleExit accepts 0..3 and rejects 4', function() {
  [0, 1, 2, 3].forEach(function(value) {
    var s = logic.defaults();
    s.idleExit = value;
    assert.ok(logic.isValid(s), String(value));
  });
  var bad = logic.defaults();
  bad.idleExit = 4;
  assert.strictEqual(logic.isValid(bad), false);
  assert.strictEqual(logic.parseResponse(JSON.stringify(bad)), null);
});

test('settings stored by 1.1.0 without idleExit read as 2 min, the rest kept', function() {
  var old = {
    presets: [2, 4, 6, 8, 10, 12, 14, 16],
    alarmPattern: 3,
    warnPattern: 1,
    warnLead: 0,
    ringLimit: 3,
    quietVibe: 1,
    shakeDismiss: 2
  };
  var storage = fakeStorage({settings: JSON.stringify(old), storageVersion: '1'});
  logic.migrateStorage(storage);
  var expected = Object.assign({}, old, {idleExit: 0, theme: 0});
  assert.deepStrictEqual(logic.readStored(storage), expected);
  var stored = Object.assign({}, old, {idleExit: 4});
  assert.strictEqual(logic.readStored(fakeStorage({settings: JSON.stringify(stored)})), null);
});

test('theme accepts 0 and 1 and rejects 2', function() {
  var dark = logic.defaults();
  dark.theme = 1;
  assert.ok(logic.isValid(dark));
  var bad = logic.defaults();
  bad.theme = 2;
  assert.strictEqual(logic.isValid(bad), false);
  assert.strictEqual(logic.parseResponse(JSON.stringify(bad)), null);
  assert.strictEqual(logic.fromPayload(watchPayload(bad, false), KEYS), null);
});

test('settings stored by 1.2.0 without theme read as light, the rest kept', function() {
  var old = logic.defaults();
  delete old.theme;
  old.idleExit = 3;
  old.presets[2] = 77;
  var storage = fakeStorage({settings: JSON.stringify(old), storageVersion: '1'});
  logic.migrateStorage(storage);
  assert.deepStrictEqual(logic.readStored(storage), Object.assign({}, old, {theme: 0}));
});

test('the full watch answer has 16 fields, theme included', function() {
  var s = logic.defaults();
  s.theme = 1;
  var payload = watchPayload(s, true);
  assert.strictEqual(Object.keys(payload).length, 16);
  assert.strictEqual(payload.THEME, 1);
  assert.deepStrictEqual(logic.fromPayload(payload, KEYS), s);
  var numbered = watchPayload(s, false);
  assert.strictEqual(Object.keys(numbered).length, 16);
  assert.strictEqual(numbered['10016'], 1);
});

test('migrateStorage sets the version and drops unreadable settings', function() {
  var broken = fakeStorage({settings: '{"alarmPattern":7}'});
  logic.migrateStorage(broken);
  assert.strictEqual(broken.values.storageVersion, '1');
  assert.strictEqual(broken.getItem('settings'), null);

  var good = fakeStorage({settings: JSON.stringify(logic.defaults())});
  logic.migrateStorage(good);
  assert.strictEqual(good.values.storageVersion, '1');
  assert.deepStrictEqual(logic.readStored(good), logic.defaults());

  var empty = fakeStorage();
  logic.migrateStorage(empty);
  assert.deepStrictEqual(empty.values, {storageVersion: '1'});
});

test('parseResponse accepts decoded and still encoded results', function() {
  var s = logic.defaults();
  s.presets[2] = 1439;
  var json = JSON.stringify(s);
  assert.deepStrictEqual(logic.parseResponse(json), s);
  assert.deepStrictEqual(logic.parseResponse(encodeURIComponent(json)), s);
});

test('parseResponse rejects what the page does not produce', function() {
  assert.strictEqual(logic.parseResponse(''), null);
  assert.strictEqual(logic.parseResponse(undefined), null);
  assert.strictEqual(logic.parseResponse('not json'), null);
  var bad = logic.defaults();
  bad.presets[0] = 0;
  assert.strictEqual(logic.parseResponse(JSON.stringify(bad)), null);
});
