/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// String concatenation `a + b` for every pair of operand widths (ASCII and
// UTF-16), with empty operands, and with results of 255, 256 and 257
// characters: the two sides of the short-concat limit (256), below which
// the result is a flat string and at or above which it is a buffered one.
// A buffered result is then extended once more. The operands are built at
// run time (by Array.prototype.join, which makes an ASCII string when every
// piece is ASCII) and combined inside a "noinline" function, so that the
// compiler folds nothing. Each result is checked against its operands'
// code units, read one at a time; the check concatenates no strings.

function cat(a, b) {
  'noinline';
  return a + b;
}

/// \return a run-time copy of \p s.
function fresh(s) {
  return s.split('').join('');
}

/// \return a run-time string of \p n characters, cycling through \p chars.
function make(chars, n) {
  var parts = [];
  for (var i = 0; i < n; ++i) parts.push(chars[i % chars.length]);
  return parts.join('');
}

var ASCII = 'abcdefghijklmnopqrstuvwxyz0123456789';
// A UTF-16 pool that also has ASCII characters, starting with one.
var UTF16 = 'AαβB中γC';

var bad = 0;
var count = 0;

/// Check that \p r is the code units of \p a followed by those of \p b.
function check(name, a, b, r) {
  ++count;
  if (r.length !== a.length + b.length) {
    ++bad;
    print('mismatch', name, 'length', r.length);
    return;
  }
  for (var i = 0; i < a.length; ++i) {
    if (r.charCodeAt(i) !== a.charCodeAt(i)) {
      ++bad;
      print('mismatch', name, 'at', i);
      return;
    }
  }
  for (var j = 0; j < b.length; ++j) {
    if (r.charCodeAt(a.length + j) !== b.charCodeAt(j)) {
      ++bad;
      print('mismatch', name, 'at', a.length + j);
      return;
    }
  }
}

/// Concatenate \p a and \p b, check the result and return it.
function run(name, a, b) {
  var r = cat(a, b);
  check(name, a, b, r);
  return r;
}

function main() {
  // The width table (5 rows).
  var widths = [
    ['ascii+ascii', fresh('abc'), fresh('de')],
    ['utf16+utf16', fresh('αβ'), fresh('γ')],
    ['utf16+ascii', fresh('αβ'), fresh('xyz')],
    ['utf16-last+ascii', fresh('abcdα'), fresh('xyz')],
    ['ascii+utf16', fresh('xyz'), fresh('α')],
  ];
  for (var i = 0; i < widths.length; ++i)
    run(widths[i][0], widths[i][1], widths[i][2]);

  // Empty operands (3 rows).
  var empties = [
    ['empty+utf16', fresh(''), fresh('α')],
    ['ascii+empty', fresh('ab'), fresh('')],
    ['empty+empty', fresh(''), fresh('')],
  ];
  for (var i = 0; i < empties.length; ++i)
    run(empties[i][0], empties[i][1], empties[i][2]);

  // The boundary: for each width pair, a left operand of 128 characters
  // and right operands of 127, 128 and 129 (results 255, 256 and 257),
  // then the 257-character result extended by "q" and by "α"
  // (4 pairs x 5 rows = 20 rows).
  var pairs = [
    ['ascii+ascii', ASCII, ASCII],
    ['utf16+utf16', UTF16, UTF16],
    ['utf16+ascii', UTF16, ASCII],
    ['ascii+utf16', ASCII, UTF16],
  ];
  var q = fresh('q');
  var alpha = fresh('α');
  for (var p = 0; p < pairs.length; ++p) {
    var name = pairs[p][0];
    var left = make(pairs[p][1], 128);
    var r257;
    for (var len = 127; len <= 129; ++len) {
      var r = run(name + ' ' + len, left, make(pairs[p][2], len));
      if (len === 129) r257 = r;
    }
    run(name + ' 257+q', r257, q);
    run(name + ' 257+alpha', r257, alpha);
  }

  // 5 + 3 + 20 = 28 rows.
  print('bad', bad, 'done', count);
}

main();

// CHECK: bad 0 done 28
