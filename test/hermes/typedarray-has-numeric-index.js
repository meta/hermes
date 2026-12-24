/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s

// A TypedArray answers `in` and Reflect.has for canonical numeric keys
// itself: only valid integer indices are present, and the prototype is not
// consulted.

var keys = [
  0, 1, 2, 10, '10', -1, '-1', 0.5, '0.5', NaN, 'NaN', -0, '-0',
  'Infinity', 1e21, '1e+21', '01', '1.0', 'foo', '1', 1n, 10n, -1n,
];
for (var k of keys) Object.prototype[k] = 1;

function check(name, obj) {
  print(name, keys.map(k => +(k in obj)).join(''));
  print(name, keys.map(k => +Reflect.has(obj, k)).join(''));
}

// Only 0, 1, -0 (which becomes "0"), '1', 1n, and the non-canonical '01',
// '1.0' and 'foo', which are inherited.
var ta = new Uint8Array(2);
check('own', ta);
// CHECK: own 11000000000100001111100
// CHECK-NEXT: own 11000000000100001111100

// The same answers when the TypedArray is a prototype, unless an object
// before it has the property.
var o = Object.create(ta);
check('proto', o);
// CHECK-NEXT: proto 11000000000100001111100
// CHECK-NEXT: proto 11000000000100001111100
Object.defineProperty(o, '10', {value: 1});
Object.defineProperty(o, 'NaN', {value: 1});
check('shadow', o);
// CHECK-NEXT: shadow 11011000011100001111110
// CHECK-NEXT: shadow 11011000011100001111110

// A detached TypedArray has no valid indices.
var detached = new Int16Array(4);
HermesInternal.detachArrayBuffer(detached.buffer);
check('detached', detached);
// CHECK-NEXT: detached 00000000000000001110000
// CHECK-NEXT: detached 00000000000000001110000

// A Proxy before the TypedArray answers through its trap.
var px = Object.create(
  new Proxy(ta, {
    has(t, k) {
      print('has', k);
      return Reflect.has(t, k);
    },
  }),
);
print(10 in px, 1 in px);
// CHECK-NEXT: has 10
// CHECK-NEXT: has 1
// CHECK-NEXT: false true
