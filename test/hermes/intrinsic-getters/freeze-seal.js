/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Object.seal and then Object.freeze of every prototype that holds or
// passes on an intrinsic getter: values are unchanged, and fast reads
// resume after each revalidation (see freeze-seal-stats.js).

var protos = [
  Object.getPrototypeOf(Uint8Array.prototype),
  Uint8Array.prototype, Int8Array.prototype, Uint8ClampedArray.prototype,
  Uint16Array.prototype, Int16Array.prototype, Uint32Array.prototype,
  Int32Array.prototype, Float16Array.prototype, Float32Array.prototype,
  Float64Array.prototype, BigUint64Array.prototype, BigInt64Array.prototype,
  ArrayBuffer.prototype, DataView.prototype, Map.prototype, Set.prototype,
];

var ab = new ArrayBuffer(16);
var u = new Uint16Array(ab, 2, 3);
var dv = new DataView(ab, 4, 8);
var m = new Map();
m.set(1, 1);
var s = new Set();
s.add(1);
s.add(2);

function readAll() {
  return [u.length, u.byteLength, u.byteOffset, ab.byteLength,
          dv.byteLength, dv.byteOffset, m.size, s.size].join(" ");
}

print(readAll());
for (var i = 0; i < 17; ++i) Object.seal(protos[i]);
print(readAll());
for (var i = 0; i < 17; ++i) Object.freeze(protos[i]);
print(readAll());
print(Object.isFrozen(protos[0]), Object.isFrozen(protos[16]));

// CHECK: 3 6 2 16 8 4 1 2
// CHECK-NEXT: 3 6 2 16 8 4 1 2
// CHECK-NEXT: 3 6 2 16 8 4 1 2
// CHECK-NEXT: true true
