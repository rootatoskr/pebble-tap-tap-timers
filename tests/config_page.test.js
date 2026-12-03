var assert = require('node:assert');
var test = require('node:test');
var vm = require('node:vm');

var logic = require('../src/pkjs/settings_logic');
var page = require('../src/pkjs/config_page');

var PREFIX = 'data:text/html;charset=utf-8;base64,';

function pageHtml(state) {
  var url = page.buildUrl(state);
  assert.ok(url.indexOf(PREFIX) === 0);
  return Buffer.from(url.slice(PREFIX.length), 'base64').toString('utf8');
}

test('buildUrl puts the state into the page and keeps the script intact', function() {
  var settings = logic.defaults();
  settings.presets[4] = 1234;
  var html = pageHtml({settings: settings, loaded: false});
  assert.ok(html.indexOf('"presets":[1,3,5,10,1234,25,30,60]') >= 0);
  assert.ok(html.indexOf('"loaded":false') >= 0);
  var script = html.slice(html.indexOf('<script>') + 8, html.indexOf('</script>'));
  assert.doesNotThrow(function() {
    new vm.Script(script);
  });
});

test('buildUrl keeps "<" out of the inline script', function() {
  var html = pageHtml({settings: logic.defaults(), loaded: true, note: '</script><b>'});
  assert.strictEqual(html.indexOf('</script><b>'), -1);
});

test('the page is plain ASCII', function() {
  var html = pageHtml({settings: logic.defaults(), loaded: true});
  assert.ok(/^[\x00-\x7f]*$/.test(html));
});

test('parsePresetText works in the page with nothing from outside', function() {
  var context = vm.createContext({});
  vm.runInContext('var parsePresetText=' + page.parsePresetText.toString() + ';', context);
  var parse = context.parsePresetText;
  assert.strictEqual(parse('1', 1, 1439), 1);
  assert.strictEqual(parse(' 1439 ', 1, 1439), 1439);
  assert.strictEqual(parse('0', 1, 1439), null);
  assert.strictEqual(parse('1440', 1, 1439), null);
  assert.strictEqual(parse('2.5', 1, 1439), null);
  assert.strictEqual(parse('-3', 1, 1439), null);
  assert.strictEqual(parse('', 1, 1439), null);
  assert.strictEqual(parse('1e2', 1, 1439), null);
});

test('every string the page asks for is defined', function() {
  var html = pageHtml({settings: logic.defaults(), loaded: true});
  var names = html.match(/data-t="[a-zA-Z]+"/g).map(function(attr) {
    return attr.slice(8, -1);
  });
  names.forEach(function(name) {
    assert.ok(page.STRINGS[name], name);
  });
});

// A minimal DOM: elements are created on first lookup by id and remember what the page sets.
function fakeElement(id) {
  return {
    id: id,
    hidden: false,
    textContent: '',
    value: '',
    checked: false,
    className: '',
    disabled: false,
    children: [],
    listeners: {},
    appendChild: function(child) {
      this.children.push(child);
    },
    addEventListener: function(name, handler) {
      this.listeners[name] = handler;
    },
    scrollIntoView: function() {},
    fire: function(name) {
      this.listeners[name]();
    }
  };
}

// Runs the page script against the fake DOM and returns the elements and the location.
function runPage(state, search) {
  var html = pageHtml(state);
  var script = html.slice(html.indexOf('<script>') + 8, html.indexOf('</script>'));
  var elements = {};
  var location = {search: search || '', href: ''};
  var context = vm.createContext({
    location: location,
    JSON: JSON,
    document: {
      getElementById: function(id) {
        if (!elements[id]) {
          elements[id] = fakeElement(id);
        }
        return elements[id];
      },
      querySelectorAll: function() {
        return [];
      },
      createElement: function() {
        return fakeElement(null);
      }
    }
  });
  vm.runInContext(script, context);
  return {elements: elements, location: location};
}

function resultOf(location, prefix) {
  assert.ok(location.href.indexOf(prefix) === 0, location.href);
  return JSON.parse(decodeURIComponent(location.href.slice(prefix.length)));
}

test('the page shows the settings it was given', function() {
  var settings = logic.defaults();
  settings.alarmPattern = 3;
  settings.quietVibe = 1;
  var page = runPage({settings: settings, loaded: true});
  assert.strictEqual(page.elements.alarmPattern.value, '3');
  assert.strictEqual(page.elements.quietVibe.checked, true);
  assert.strictEqual(page.elements.shakeDismiss.value, '1');
  assert.deepStrictEqual(page.elements.presets.children.map(function(input) {
    return input.value;
  }), ['1', '3', '5', '10', '15', '25', '30', '60']);
});

test('Save returns the edited settings through pebblejs://close#', function() {
  var page = runPage({settings: logic.defaults(), loaded: true});
  page.elements.warnLead.value = '3';
  page.elements.warnLead.fire('change');
  page.elements.shakeDismiss.value = '0';
  page.elements.shakeDismiss.fire('change');
  var preset = page.elements.presets.children[7];
  preset.value = ' 90 ';
  preset.fire('input');
  page.elements.save.fire('click');
  var expected = logic.defaults();
  expected.warnLead = 3;
  expected.shakeDismiss = 0;
  expected.presets[7] = 90;
  assert.deepStrictEqual(resultOf(page.location, 'pebblejs://close#'), expected);
  assert.deepStrictEqual(logic.parseResponse(decodeURIComponent(page.location.href.slice(17))), expected);
});

test('shake to dismiss is a choice of Off, One shake and Two shakes', function() {
  var page = runPage({settings: logic.defaults(), loaded: true});
  var options = page.elements.shakeDismiss.children.map(function(option) {
    return [option.value, option.textContent];
  });
  assert.deepStrictEqual(options, [['0', 'Off'], ['2', 'One shake'], ['1', 'Two shakes']]);
  // A stored 1 (the former "on") shows as Two shakes.
  assert.strictEqual(page.elements.shakeDismiss.value, '1');
  assert.strictEqual(options.filter(function(o) { return o[0] === page.elements.shakeDismiss.value; })[0][1],
    'Two shakes');
  page.elements.shakeDismiss.value = '2';
  page.elements.shakeDismiss.fire('change');
  page.elements.save.fire('click');
  assert.strictEqual(resultOf(page.location, 'pebblejs://close#').shakeDismiss, 2);
});

test('the page shows a stored One shake', function() {
  var settings = logic.defaults();
  settings.shakeDismiss = 2;
  var page = runPage({settings: settings, loaded: true});
  assert.strictEqual(page.elements.shakeDismiss.value, '2');
});

test('exit when no timers is a choice of Off, 1 min, 2 min and 5 min', function() {
  var page = runPage({settings: logic.defaults(), loaded: true});
  var options = page.elements.idleExit.children.map(function(option) {
    return [option.value, option.textContent];
  });
  assert.deepStrictEqual(options, [['1', 'Off'], ['2', '1 min'], ['0', '2 min'], ['3', '5 min']]);
  // A stored 0 (also every blob from before 1.2.0) shows as 2 min.
  assert.strictEqual(page.elements.idleExit.value, '0');
  assert.strictEqual(options.filter(function(o) { return o[0] === page.elements.idleExit.value; })[0][1], '2 min');
  page.elements.idleExit.value = '1';
  page.elements.idleExit.fire('change');
  page.elements.save.fire('click');
  assert.strictEqual(resultOf(page.location, 'pebblejs://close#').idleExit, 1);
});

test('theme is a choice of Light and Dark', function() {
  var page = runPage({settings: logic.defaults(), loaded: true});
  var options = page.elements.theme.children.map(function(option) {
    return [option.value, option.textContent];
  });
  assert.deepStrictEqual(options, [['0', 'Light'], ['1', 'Dark']]);
  assert.strictEqual(page.elements.theme.value, '0');
  page.elements.theme.value = '1';
  page.elements.theme.fire('change');
  page.elements.save.fire('click');
  assert.strictEqual(resultOf(page.location, 'pebblejs://close#').theme, 1);
});

test('the shake setting is a select, not a checkbox', function() {
  var html = pageHtml({settings: logic.defaults(), loaded: true});
  assert.ok(html.indexOf('<select id="shakeDismiss">') > 0);
  assert.strictEqual(html.indexOf('type="checkbox" id="shakeDismiss"'), -1);
});

test('Save goes to return_to when the emulator passes one', function() {
  var page = runPage({settings: logic.defaults(), loaded: true},
    '?return_to=' + encodeURIComponent('http://localhost:1234/close?'));
  page.elements.save.fire('click');
  assert.deepStrictEqual(resultOf(page.location, 'http://localhost:1234/close?'), logic.defaults());
});

test('without the watch settings the first Save only warns', function() {
  // The fake DOM does not read the markup, so the initial hidden state is checked in the HTML.
  assert.ok(pageHtml({settings: logic.defaults(), loaded: false})
    .indexOf('<div id="not-loaded" class="message" data-t="notLoaded" hidden></div>') >= 0);
  var page = runPage({settings: logic.defaults(), loaded: false});
  page.elements.save.fire('click');
  assert.strictEqual(page.location.href, '');
  assert.strictEqual(page.elements['not-loaded'].hidden, false);
  page.elements.save.fire('click');
  assert.deepStrictEqual(resultOf(page.location, 'pebblejs://close#'), logic.defaults());
});

test('a wrong preset blocks Save and names the preset', function() {
  var page = runPage({settings: logic.defaults(), loaded: true});
  var preset = page.elements.presets.children[2];
  preset.value = '0';
  preset.fire('input');
  assert.strictEqual(page.elements.save.disabled, true);
  assert.strictEqual(preset.className, 'bad');
  assert.strictEqual(page.elements['preset-error'].hidden, false);
  assert.ok(page.elements['preset-error'].textContent.indexOf('Preset 3') === 0);
  preset.value = '1439';
  preset.fire('input');
  assert.strictEqual(page.elements.save.disabled, false);
  assert.strictEqual(page.elements['preset-error'].hidden, true);
});

test('every select has one option per value the watch accepts', function() {
  logic.FIELDS.forEach(function(field) {
    var options = page.OPTIONS[field.name];
    if (options) {
      assert.strictEqual(options.length, field.max + 1, field.name);
      var values = options.map(function(entry, index) {
        return Array.isArray(entry) ? entry[0] : index;
      }).sort();
      assert.deepStrictEqual(values, options.map(function(entry, index) { return index; }), field.name);
    }
  });
  assert.deepStrictEqual(Object.keys(page.OPTIONS).sort(),
    ['alarmPattern', 'idleExit', 'ringLimit', 'shakeDismiss', 'theme', 'warnLead', 'warnPattern']);
});
