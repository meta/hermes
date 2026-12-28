/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Deleting %TypedArray%.prototype.length and re-adding the original
// descriptor: reads are correct throughout, and fast reads resume (see
// recovery-stats.js).

var TA = Object.getPrototypeOf(Uint8Array.prototype);
var desc = Object.getOwnPropertyDescriptor(TA, "length");
var u = new Uint8Array(4);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

delete TA.length;
print(u.length, u.byteLength);

Object.defineProperty(TA, "length", desc);
print(Object.getOwnPropertyDescriptor(TA, "length").get === desc.get);
sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

// CHECK: 40
// CHECK-NEXT: undefined 4
// CHECK-NEXT: true
// CHECK-NEXT: 40
