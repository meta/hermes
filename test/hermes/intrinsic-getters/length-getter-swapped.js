/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// %TypedArray%.prototype.byteLength's getter installed on
// %TypedArray%.prototype as `length` (an in-place redefinition with a getter
// of the same group): `length` reads return the byte length, 6 for a
// Uint16Array(3), as without the fast path.

var u = new Uint16Array(3);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

var TAProto = Object.getPrototypeOf(Uint16Array.prototype);
Object.defineProperty(
    TAProto, "length", Object.getOwnPropertyDescriptor(TAProto, "byteLength"));
print(u.length);
sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

// CHECK: 30
// CHECK-NEXT: 6
// CHECK-NEXT: 60
