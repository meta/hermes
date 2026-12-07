/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 *
 * @format
 */

// Many RegExp.prototype[@@match] and [@@replace] calls on a short string, so
// that the time is dominated by the per-call prologue (reading the receiver's
// flags) rather than by the matching itself.

var start = Date.now();

var numIter = 200000;
var s = 'abcabc';
var rx = /b/g;

var _SymbolMatch = Symbol.match;
var _SymbolReplace = Symbol.replace;
var total = 0;
for (var i = 0; i < numIter; i++) {
  total += rx[_SymbolMatch](s).length;
  total += rx[_SymbolReplace](s, 'x').length;
}

print('done', total);

var end = Date.now();
print("Time: " + (end - start));
