/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// An own `length` on Uint8ClampedArray.prototype only.
// Uint8ClampedArray reads see it; every other kind reads through the getter,
// unchanged.

var all = [
  new Uint8Array(1), new Int8Array(2), new Uint8ClampedArray(3),
  new Uint16Array(4), new Int16Array(5), new Uint32Array(6),
  new Int32Array(7), new Float16Array(8), new Float32Array(9),
  new Float64Array(10), new BigUint64Array(11), new BigInt64Array(12),
];
var target = new Uint8ClampedArray(20);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += target.length;
print(sum);

Object.defineProperty(Uint8ClampedArray.prototype, "length", {get: () => 77});
var lens = [];
for (var i = 0; i < 12; ++i) lens.push(all[i].length);
print(lens.join(" "));
print(target.length, target.byteLength);

// CHECK: 200
// CHECK-NEXT: 1 2 77 4 5 6 7 8 9 10 11 12
// CHECK-NEXT: 77 20
