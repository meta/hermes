/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -script -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -script -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -script -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -script -O -exec %s | %FileCheck --match-full-lines %s

// The global variables of a pattern are properties of the global object, so
// they hold JavaScript values, also with an integer type in the annotation.

'use strict';

var [a, [b]]: [i32, [?u32]] = [-5, [4294967295]];
print(a, b, globalThis.a, globalThis.b);
// CHECK: -5 4294967295 -5 4294967295

var {c, d: e}: {c: i32, d: u32 | string} = {c: 7, d: 's'};
print(c, e);
// CHECK-NEXT: 7 s
c = 0.5;
e = 'other';
print(c, e);
// CHECK-NEXT: 0.5 other

// The types of the values are inferred.
var {f, g} = {f: (-1: i32), g: (4294967295: u32)};
print(f, g, f + g);
// CHECK-NEXT: -1 4294967295 4294967294

for (var {i}: {i: i32} = {i: 0}; i < 2; ++i)
  print(i);
// CHECK-NEXT: 0
// CHECK-NEXT: 1

{
  var [h]: [u32] = [3000000000];
}
function read(): u32 {
  return h;
}
print(read());
// CHECK-NEXT: 3000000000
globalThis.h = -1;
try {
  read();
} catch (e) {
  print(e.message, h);
}
// CHECK-NEXT: Checked cast failed -1

// These are no properties, and hold integers.
let [k]: [i32] = [-2147483647];
k -= 1;
print(k, typeof globalThis.k);
// CHECK-NEXT: -2147483648 undefined
