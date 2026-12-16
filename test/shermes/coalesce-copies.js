/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// Loops whose values are copies of each other. Coalescing may merge copies
// of the same value, and must keep apart values that are live at the same
// time but differ.

// The accumulator and the phi after the loop hold the same value.
function product(n) {
  var p = n;
  while (--n > 1) p *= n;
  return p;
}

// The old value of the accumulator is still read after the update.
function lastTwo(n) {
  var prev = 0, cur = 0;
  for (var i = 1; i <= n; ++i) {
    prev = cur;
    cur += i;
  }
  return prev + ':' + cur;
}

// Each iteration swaps the two values.
function swap(a, b, n) {
  for (var i = 0; i < n; ++i) {
    var t = a;
    a = b;
    b = t;
  }
  return a + b;
}

// Three values rotate, and the loop leaves through break or continues early.
function rotate(n) {
  var x = 'x', y = 'y', z = 'z';
  for (var i = 0; ; ++i) {
    if (i === n) break;
    var t = x;
    x = y;
    y = z;
    z = t;
    if (i % 2) continue;
  }
  return x + y + z;
}

// A copy of the loop phi is read after the latch has written the phi.
function trail(s) {
  var c = '', last = '';
  for (var i = 0; i < s.length; ++i) {
    last = c;
    c = s[i];
  }
  return last + c;
}

print(product(6), product(1), lastTwo(4), swap('A', 'B', 3));
// CHECK: 720 1 6:10 BA
print(rotate(0), rotate(1), rotate(2), rotate(4), trail('abc'), trail(''));
// CHECK-NEXT: xyz yzx zxy yzx bc
