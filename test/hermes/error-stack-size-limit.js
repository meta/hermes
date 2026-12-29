/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -g1 -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// The error for a string or a BigInt that gets too large has the line where it
// happened.

let long = 'a';
try { for (;;) long += long; } catch (e) {}

function join(o, str) {
  const s = '' + str;
  o.x;
  return s +
    s;
}
try {
  join({}, long);
} catch (e) {
  print(e.name, /:(\d+):\d+\)/.exec(e.stack)[1]);
}
// CHECK: RangeError 20

function pow(n) {
  const b = 1n + (n ? 1n : 0n);
  return b **
    100000000000n;
}
try {
  pow(1);
} catch (e) {
  print(e.name, /:(\d+):\d+\)/.exec(e.stack)[1]);
}
// CHECK-NEXT: RangeError 32
