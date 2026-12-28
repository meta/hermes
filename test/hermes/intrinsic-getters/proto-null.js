/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// A per-kind prototype whose parent becomes null: its instances no longer
// reach the getters; other kinds read through the getters.

var u = new Uint8Array(4);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

Object.setPrototypeOf(Uint8Array.prototype, null);
var i8 = new Int8Array(3);
print(u.length, i8.length);

// CHECK: 40
// CHECK-NEXT: undefined 3
