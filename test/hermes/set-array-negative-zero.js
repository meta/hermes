/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// The Set constructor stores -0 as +0 on its array fast path.

function show(set) {
  print(1 / set.values().next().value, set.size);
}

show(new Set([-0]));
// CHECK: Infinity 1
show(new Set([-0, 0]));
// CHECK-NEXT: Infinity 1
show(new Set().add(-0));
// CHECK-NEXT: Infinity 1
show(new Set([-0].values()));
// CHECK-NEXT: Infinity 1

// A hole read through the prototype.
var a = [, 1];
Object.defineProperty(Array.prototype, 0, {
  get: function () { return -0; },
  configurable: true,
});
show(new Set(a));
// CHECK-NEXT: Infinity 2
delete Array.prototype[0];
