/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// The ownKeys invariant checks compare the target's index keys with the
// trap result, which holds them as strings.

function keys(target, trapKeys) {
  var p = new Proxy(target, {
    ownKeys() {
      return trapKeys(target);
    },
  });
  try {
    print(JSON.stringify(Reflect.ownKeys(p)));
  } catch (e) {
    print(e.name);
  }
}

// Non-extensible target: every target key must be in the trap result.
keys(Object.preventExtensions({123: 'bar'}), t => Reflect.ownKeys(t));
// CHECK: ["123"]

// Frozen target: index keys are also non-configurable.
keys(Object.freeze({0: 1, a: 2}), t => Reflect.ownKeys(t));
// CHECK-NEXT: ["0","a"]
keys(Object.freeze([1, 2]), t => Reflect.ownKeys(t));
// CHECK-NEXT: ["0","1","length"]

// Extensible target with a non-configurable index property.
var t = {};
Object.defineProperty(t, '5', {value: 1});
keys(t, () => ['5', 'x']);
// CHECK-NEXT: ["5","x"]

// String wrapper index keys are non-configurable.
keys(Object.preventExtensions(new String('ab')), t => Reflect.ownKeys(t));
// CHECK-NEXT: ["0","1","length"]

// The target is itself a proxy without an ownKeys trap.
keys(new Proxy(Object.freeze([7]), {}), t => Reflect.ownKeys(t));
// CHECK-NEXT: ["0","length"]

// A missing index key still violates the invariants.
keys(Object.freeze({0: 1, a: 2}), () => ['a']);
// CHECK-NEXT: TypeError
keys(t, () => ['x']);
// CHECK-NEXT: TypeError
keys(Object.preventExtensions({7: 1}), () => []);
// CHECK-NEXT: TypeError
