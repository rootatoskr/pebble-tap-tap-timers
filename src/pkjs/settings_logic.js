// Pure settings logic for the phone: defaults, validation, the message to the watch, reading the
// watch's answer, localStorage and the page result. No Pebble or DOM here, so Node tests run it.

var PRESET_COUNT = 8;
var PRESET_MIN = 1;
var PRESET_MAX = 1439;
var STORAGE_KEY = 'settings';
var VERSION_KEY = 'storageVersion';
var STORAGE_VERSION = 1;

// Same order and ranges as the watch's Settings struct (settings_core.h).
var FIELDS = [
  {name: 'alarmPattern', key: 'ALARM_PATTERN', max: 3, def: 2},
  {name: 'warnPattern', key: 'WARN_PATTERN', max: 1, def: 0},
  {name: 'warnLead', key: 'WARN_LEAD', max: 3, def: 2},
  {name: 'ringLimit', key: 'RING_LIMIT', max: 3, def: 2},
  {name: 'quietVibe', key: 'QUIET_VIBE', max: 1, def: 0},
  // 0 = off, 1 = two shakes, 2 = one shake (1 is the former "on").
  {name: 'shakeDismiss', key: 'SHAKE_DISMISS', max: 2, def: 1},
  // 0 = 2 min (the default), 1 = off, 2 = 1 min, 3 = 5 min.
  {name: 'idleExit', key: 'IDLE_EXIT', max: 3, def: 0},
  // 0 = light (the default), 1 = dark.
  {name: 'theme', key: 'THEME', max: 1, def: 0}
];
var DEFAULT_PRESETS = [1, 3, 5, 10, 15, 25, 30, 60];

function defaults() {
  var settings = {presets: DEFAULT_PRESETS.slice()};
  FIELDS.forEach(function(field) {
    settings[field.name] = field.def;
  });
  return settings;
}

function isWhole(value) {
  return typeof value === 'number' && value === Math.floor(value);
}

function isValidPreset(value) {
  return isWhole(value) && value >= PRESET_MIN && value <= PRESET_MAX;
}

function isValid(settings) {
  if (!settings || typeof settings !== 'object' || !Array.isArray(settings.presets) ||
      settings.presets.length !== PRESET_COUNT) {
    return false;
  }
  for (var i = 0; i < FIELDS.length; i++) {
    var value = settings[FIELDS[i].name];
    if (!isWhole(value) || value < 0 || value > FIELDS[i].max) {
      return false;
    }
  }
  return settings.presets.every(isValidPreset);
}

// Only the known fields, so nothing extra from the page or storage travels further.
function clean(settings) {
  var result = {presets: settings.presets.slice()};
  FIELDS.forEach(function(field) {
    result[field.name] = settings[field.name];
  });
  return result;
}

// The message for the watch with only the fields that differ from ``before``. Without ``before``
// (the watch's settings never arrived) every field is sent, so the watch ends up with all of them.
function changedMessage(before, after, keys) {
  var message = {};
  FIELDS.forEach(function(field) {
    if (!before || before[field.name] !== after[field.name]) {
      message[String(keys[field.key])] = after[field.name];
    }
  });
  for (var i = 0; i < PRESET_COUNT; i++) {
    if (!before || before.presets[i] !== after.presets[i]) {
      message[String(keys.PRESETS + i)] = after.presets[i];
    }
  }
  return message;
}

// PebbleKit JS may name a received key or give its number; array keys past the first have no name.
function payloadValue(payload, name, number) {
  if (name !== null && payload[name] !== undefined) {
    return payload[name];
  }
  return payload[String(number)];
}

// Reads all fields of the watch's answer. Returns null unless every field is there and valid,
// so a partial or broken answer never replaces what is stored.
function fromPayload(payload, keys) {
  if (!payload) {
    return null;
  }
  var settings = {presets: []};
  FIELDS.forEach(function(field) {
    settings[field.name] = payloadValue(payload, field.key, keys[field.key]);
  });
  for (var i = 0; i < PRESET_COUNT; i++) {
    settings.presets.push(payloadValue(payload, i === 0 ? 'PRESETS' : null, keys.PRESETS + i));
  }
  return isValid(settings) ? settings : null;
}

function readStored(storage) {
  var raw = storage.getItem(STORAGE_KEY);
  if (raw === null) {
    return null;
  }
  try {
    var settings = JSON.parse(raw);
    // Stored before 1.2.0 (no idle exit) or 1.3.0 (no theme): a missing setting gets its default,
    // the rest is kept.
    if (settings && typeof settings === 'object') {
      ['idleExit', 'theme'].forEach(function(name) {
        if (settings[name] === undefined) {
          settings[name] = 0;
        }
      });
    }
    return isValid(settings) ? clean(settings) : null;
  } catch (e) {
    return null;
  }
}

function store(storage, settings) {
  storage.setItem(STORAGE_KEY, JSON.stringify(clean(settings)));
}

// Version 1 is the first layout. Anything stored that does not read back as valid settings is
// dropped, so the page falls back to the defaults and asks the watch again.
function migrateStorage(storage) {
  if (storage.getItem(VERSION_KEY) !== String(STORAGE_VERSION)) {
    storage.setItem(VERSION_KEY, String(STORAGE_VERSION));
  }
  if (storage.getItem(STORAGE_KEY) !== null && readStored(storage) === null) {
    storage.removeItem(STORAGE_KEY);
  }
}

// The page returns ``pebblejs://close#`` + encodeURIComponent(JSON). The phone app decodes it once
// before ``webviewclosed``; a raw, still encoded string is accepted too.
function parseResponse(response) {
  if (!response) {
    return null;
  }
  var settings = null;
  try {
    settings = JSON.parse(response);
  } catch (e) {
    try {
      settings = JSON.parse(decodeURIComponent(response));
    } catch (e2) {
      return null;
    }
  }
  return isValid(settings) ? clean(settings) : null;
}

module.exports = {
  PRESET_COUNT: PRESET_COUNT,
  PRESET_MIN: PRESET_MIN,
  PRESET_MAX: PRESET_MAX,
  FIELDS: FIELDS,
  defaults: defaults,
  isValid: isValid,
  isValidPreset: isValidPreset,
  changedMessage: changedMessage,
  fromPayload: fromPayload,
  readStored: readStored,
  store: store,
  migrateStorage: migrateStorage,
  parseResponse: parseResponse
};
