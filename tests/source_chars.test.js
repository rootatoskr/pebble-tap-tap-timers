var assert = require('node:assert');
var fs = require('node:fs');
var path = require('node:path');
var test = require('node:test');

// Raw U+2028 and U+2029 end a line inside a JS regex or string literal and broke config_page.js once.
// The characters are built with fromCharCode so this file itself stays free of them.
var SEPARATORS = [String.fromCharCode(0x2028), String.fromCharCode(0x2029)];

test('the phone code has no raw line or paragraph separators', function() {
  var dir = path.join(__dirname, '..', 'src', 'pkjs');
  var files = fs.readdirSync(dir).filter(function(name) {
    return /\.js$/.test(name);
  });
  assert.ok(files.length > 0);
  files.forEach(function(name) {
    var source = fs.readFileSync(path.join(dir, name), 'utf8');
    SEPARATORS.forEach(function(separator) {
      assert.strictEqual(source.indexOf(separator), -1, name);
    });
  });
});
