/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s

// Setting the same value is valid.
({}).__proto__.__proto__ = ({}).__proto__.__proto__;

try {
  ({}).__proto__.__proto__ = {};
} catch (e) {
  print(e.name, e.message);
}
// CHECK: TypeError Cannot set prototype of immutable prototype object

// Reflect.setPrototypeOf reports failure by returning false.
print(Reflect.setPrototypeOf(Object.prototype, {}));
// CHECK-NEXT: false
print(Reflect.setPrototypeOf(Object.prototype, null));
// CHECK-NEXT: true
print(Reflect.setPrototypeOf(globalThis, {}));
// CHECK-NEXT: false

// A Proxy without a setPrototypeOf trap forwards the false result.
print(Reflect.setPrototypeOf(new Proxy(Object.prototype, {}), {}));
// CHECK-NEXT: false

try {
  Object.setPrototypeOf(Object.prototype, {});
} catch (e) {
  print(e.name, e.message);
}
// CHECK-NEXT: TypeError Cannot set prototype of immutable prototype object
