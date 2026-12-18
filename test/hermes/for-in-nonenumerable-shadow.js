/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// for-in does not visit a prototype property hidden by a non-enumerable
// property with the same name earlier in the chain.

function keys(o) {
  var res = [];
  for (var k in o) res.push(k);
  return res.join(',');
}

var proto = {a: 1, b: 2, 0: 'x', 1: 'y'};
var o = Object.create(proto);
Object.defineProperty(o, 'a', {value: 3, enumerable: false});
Object.defineProperty(o, 0, {value: 'z', enumerable: false});
o.c = 4;
print(keys(o));
// CHECK: c,1,b

// Through two levels.
var o2 = Object.create(o);
o2.d = 5;
print(keys(o2));
// CHECK-NEXT: d,c,1,b

// Arrays and strings still enumerate their elements.
print(keys([10, 20]), keys(new String('ab')));
// CHECK-NEXT: 0,1 0,1

// A property made non-enumerable during iteration is skipped.
var o3 = {x: 1, y: 2};
var seen = [];
for (var k in o3) {
  seen.push(k);
  if (k === 'x') Object.defineProperty(o3, 'y', {enumerable: false});
}
print(seen.join(','));
// CHECK-NEXT: x
