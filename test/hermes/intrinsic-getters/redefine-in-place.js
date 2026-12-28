/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Redefining %TypedArray%.prototype.length in place (same flags) keeps the
// holder's class; the epoch bump in updateOwnProperty makes the next read
// see the new getter.

var TA = Object.getPrototypeOf(Uint8Array.prototype);
var u = new Uint8Array(4);
var i16 = new Int16Array(2);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

Object.defineProperty(TA, "length", {get() { return 42; }});
print(u.length, i16.length);
print(u.byteLength, i16.byteOffset);

// CHECK: 40
// CHECK-NEXT: 42 42
// CHECK-NEXT: 4 0
