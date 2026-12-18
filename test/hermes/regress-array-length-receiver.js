/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Setting an array's "length" with a different receiver stores on the
// receiver, not on the array.

// Reflect.set with an ordinary receiver creates the property on it.
var arr = [1, 2, 3];
var receiver = {};
print(Reflect.set(arr, 'length', 1, receiver), arr.length, receiver.length);
// CHECK: true 3 1
print(Reflect.set(arr, ['length'], 0, receiver), arr.length, receiver.length);
// CHECK-NEXT: true 3 0

// With another array as the receiver, its length is set with the usual
// semantics.
var other = [1, 2, 3, 4];
print(Reflect.set(arr, 'length', 2, other), arr.length, JSON.stringify(other));
// CHECK-NEXT: true 3 [1,2]

// A Proxy over an array without a set trap goes through the proxy's
// defineProperty trap.
var log = [];
var p = new Proxy([], {
  defineProperty(target, key, desc) {
    log.push(String(key));
    return Reflect.defineProperty(target, key, desc);
  },
});
p.push('a', 'b');
log.push('|');
p.length = 1;
log.push('|');
p['length'] = 0;
print(log.join(' '), p.length);
// CHECK-NEXT: 0 1 length | length | length 0

// The computed path, with a non-literal key.
var key = 'length';
log = [];
var p2 = new Proxy([1, 2], {
  defineProperty(target, k, desc) {
    log.push(String(k));
    return Reflect.defineProperty(target, k, desc);
  },
});
p2[key] = 1;
print(log.join(' '), p2.length);
// CHECK-NEXT: length 1

// If the proxy reports a non-writable length, a strict store throws without
// calling defineProperty.
var defines = 0;
var p3 = new Proxy([0], {
  getOwnPropertyDescriptor(t, k) {
    Object.defineProperty(t, k, {writable: false});
    return Object.getOwnPropertyDescriptor(t, k);
  },
  defineProperty(t, k, d) {
    ++defines;
    return Reflect.defineProperty(t, k, d);
  },
});
try {
  (function () {
    'use strict';
    p3.length = 1;
  })();
  print('no throw');
} catch (e) {
  print(e.constructor.name, defines);
}
// CHECK-NEXT: TypeError 0
