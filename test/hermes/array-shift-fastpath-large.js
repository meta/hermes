/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -gc-sanitize-handles=0 -gc-max-heap=16M %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes -gc-sanitize-handles=0 -gc-max-heap=16M %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-gc-sanitize-handles=0,-gc-max-heap=16M | %FileCheck --match-full-lines %s

// Array.prototype.shift and Array.prototype.unshift of a large array that
// passes arrayFastPathCheck(), when its storage cannot grow any more. A failed
// unshift must leave the array as it was.

// Fill the storage until it cannot grow. The last elements are young objects.
var a = [];
try {
  for (;;) a.push('s');
} catch (e) {
  print(e.name);
}
// CHECK: RangeError
var n = a.length;
print(n > 500000);
// CHECK-NEXT: true
for (var i = 0; i < 1000; i++) a[n - 1000 + i] = {v: i};
a[0] = 0.5;

function check(first, offset) {
  var ok = a[0] === first;
  for (var i = 0; i < 1000; i++) ok = ok && a[n - 1000 + i + offset].v === i;
  return ok;
}

try {
  a.unshift('x');
} catch (e) {
  print(e.name, a.length === n, check(0.5, 0));
}
// CHECK-NEXT: RangeError true true
try {
  a.unshift('x', 'y', 'z');
} catch (e) {
  print(e.name, a.length === n, check(0.5, 0));
}
// CHECK-NEXT: RangeError true true

// There is room again after removing elements.
print(a.shift(), a.shift(), a.length === n - 2, check('s', -2));
// CHECK-NEXT: 0.5 s true true
print(a.unshift({v: 'new'}) === n - 1, a[0].v, a[1], check(a[0], -1));
// CHECK-NEXT: true new s true
gc();
print(a.length === n - 1, a[0].v, check(a[0], -1));
// CHECK-NEXT: true new true
