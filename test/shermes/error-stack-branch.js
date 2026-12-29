/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -g1 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -g1 -exec %s | %FileCheck --match-full-lines %s

// The location of an instruction must be recorded again, if another block with
// the same location was emitted just before it but did not run just before it.

'use strict';
(function () {
  function get(o) {
    'inline';
    return o.x;
  }
  // The same location, inlined into two branches.
  function branches(a, b, o, p) {
    var q = p.first;
    if (a) return get(o);
    if (b) { get(o); return 1; }
    return 3;
  }
  // Inlined in front of a loop and into it, where the previous iteration
  // recorded another location.
  function loop(o, p) {
    get(p);
    for (var i = 0; i < 2; ++i) {
      get(i ? o : p);
      if (p.first) print('unreachable');
    }
  }
  // The same without inlining: for-of gets every element at one location.
  function forOf(iter) {
    for (var x of iter)
      x.first;
  }
  // If the body throws, the handler that closes the iterator calls return().
  function closing(iter) {
    for (var x of iter) {
      x.first.second;
    }
  }
  globalThis.branches = branches;
  globalThis.loop = loop;
  globalThis.forOf = forOf;
  globalThis.closing = closing;
})();

// \return the line of the given frame of the exception that f() throws. Frame 1
// is the innermost one.
function line(f, frame) {
  try {
    f();
  } catch (e) {
    return /:(\d+):\d+\)/.exec(e.stack.split('\n')[frame])[1];
  }
}
print(line(function () { globalThis.branches(false, true, null, {}); }, 1));
// CHECK: 18
print(line(function () { globalThis.branches(true, false, null, {}); }, 1));
// CHECK-NEXT: 18
print(line(function () { globalThis.loop(null, {}); }, 1));
// CHECK-NEXT: 18

var count = 0;
print(line(function () {
  globalThis.forOf({
    [Symbol.iterator]() { return this; },
    next() { return count++ ? 1 : {value: {}}; },
  });
}, 1));
// CHECK-NEXT: 38

try {
  globalThis.closing({
    [Symbol.iterator]() { return this; },
    next() { return {value: {}}; },
    return() { print(line(function () { throw Error(); }, 4)); },
  });
} catch (e) {}
// CHECK-NEXT: 45
