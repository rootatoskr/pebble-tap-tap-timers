var keys = require('message_keys');
var configPage = require('./config_page');
var logic = require('./settings_logic');

var MAX_ATTEMPTS = 3;
var RETRY_DELAY_MS = 1000;

// One transfer at a time. A message that comes while one is on its way waits here; a newer one is
// merged into it, so the watch gets the latest value of every field.
var sending = false;
var waiting = null;

// Sends a message, repeating it after a failure. Gives up after MAX_ATTEMPTS.
function sendReliably(message, onSuccess, onGiveUp, attempt) {
  attempt = attempt || 1;
  Pebble.sendAppMessage(message, onSuccess, function() {
    if (attempt >= MAX_ATTEMPTS) {
      onGiveUp();
      return;
    }
    setTimeout(function() {
      sendReliably(message, onSuccess, onGiveUp, attempt + 1);
    }, RETRY_DELAY_MS);
  });
}

function sendNext() {
  if (sending || waiting === null) {
    return;
  }
  var message = waiting;
  waiting = null;
  sending = true;
  console.log('Settings: sending ' + JSON.stringify(message));
  sendReliably(message, function() {
    sending = false;
    console.log('Settings: the watch accepted the message');
    sendNext();
  }, function() {
    sending = false;
    console.log('Settings: the watch did not accept the message after ' + MAX_ATTEMPTS + ' attempts');
    sendNext();
  });
}

function queueMessage(message) {
  if (waiting === null) {
    waiting = {};
  }
  Object.keys(message).forEach(function(key) {
    waiting[key] = message[key];
  });
  sendNext();
}

Pebble.addEventListener('ready', function() {
  logic.migrateStorage(localStorage);
  var request = {};
  request[String(keys.REQUEST_SETTINGS)] = 1;
  queueMessage(request);
});

// The watch answers every settings message, and REQUEST_SETTINGS, with all its fields.
Pebble.addEventListener('appmessage', function(e) {
  console.log('Settings: payload from the watch ' + JSON.stringify(e.payload));
  var settings = logic.fromPayload(e.payload, keys);
  if (!settings) {
    console.log('Settings: the payload is not a complete set of settings');
    return;
  }
  logic.store(localStorage, settings);
  console.log('Settings: stored the watch settings');
});

Pebble.addEventListener('showConfiguration', function() {
  var stored = logic.readStored(localStorage);
  Pebble.openURL(configPage.buildUrl({settings: stored || logic.defaults(), loaded: stored !== null}));
});

Pebble.addEventListener('webviewclosed', function(e) {
  var settings = logic.parseResponse(e.response);
  if (!settings) {
    console.log('Settings: the page closed without a valid result');
    return;
  }
  var message = logic.changedMessage(logic.readStored(localStorage), settings, keys);
  if (Object.keys(message).length === 0) {
    console.log('Settings: nothing changed');
    return;
  }
  queueMessage(message);
});
