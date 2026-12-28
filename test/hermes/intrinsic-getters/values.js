/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Every (group, name) of the intrinsic getters, on each of the 12 typed
// array kinds: a view with its own buffer, a view at an offset, a
// zero-length view and a view of a zero-size buffer; ArrayBuffer, DataView,
// Map and Set. Names of another group read as undefined.

function taProps(a) {
  return a.length + " " + a.byteLength + " " + a.byteOffset;
}

var kinds = [
  Uint8Array, Int8Array, Uint8ClampedArray, Uint16Array, Int16Array,
  Uint32Array, Int32Array, Float16Array, Float32Array, Float64Array,
  BigUint64Array, BigInt64Array,
];
for (var i = 0; i < 12; ++i) {
  var K = kinds[i];
  var buf = new ArrayBuffer(64);
  var full = new K(5);
  var view = new K(buf, 8, 3);
  var empty = new K(buf, 16, 0);
  var zero = new K(0);
  print(i, taProps(full), taProps(view), taProps(empty), taProps(zero));
}

var ab = new ArrayBuffer(64);
var ab0 = new ArrayBuffer(0);
print("ArrayBuffer", ab.byteLength, ab0.byteLength);

var dv = new DataView(ab, 8, 16);
var dv0 = new DataView(ab0);
var dvEnd = new DataView(ab, 64);
print("DataView", dv.byteLength, dv.byteOffset, dv0.byteLength,
      dv0.byteOffset, dvEnd.byteLength, dvEnd.byteOffset);

var m = new Map();
m.set(1, 1);
m.set(2, 2);
m.set(3, 3);
var mAfterAdds = m.size;
m.delete(2);
print("Map", mAfterAdds, m.size, new Map().size);

var s = new Set();
s.add(1);
s.add(2);
s.add(3);
var sAfterAdds = s.size;
s.delete(1);
s.delete(3);
print("Set", sAfterAdds, s.size, new Set().size);

var u8 = new Uint8Array(4);
print("other names", u8.size, ab.length, ab.byteOffset, ab.size,
      dv.length, dv.size, m.length, m.byteLength, s.length, s.byteOffset);

// CHECK: 0 5 5 0 3 3 8 0 0 16 0 0 0
// CHECK-NEXT: 1 5 5 0 3 3 8 0 0 16 0 0 0
// CHECK-NEXT: 2 5 5 0 3 3 8 0 0 16 0 0 0
// CHECK-NEXT: 3 5 10 0 3 6 8 0 0 16 0 0 0
// CHECK-NEXT: 4 5 10 0 3 6 8 0 0 16 0 0 0
// CHECK-NEXT: 5 5 20 0 3 12 8 0 0 16 0 0 0
// CHECK-NEXT: 6 5 20 0 3 12 8 0 0 16 0 0 0
// CHECK-NEXT: 7 5 10 0 3 6 8 0 0 16 0 0 0
// CHECK-NEXT: 8 5 20 0 3 12 8 0 0 16 0 0 0
// CHECK-NEXT: 9 5 40 0 3 24 8 0 0 16 0 0 0
// CHECK-NEXT: 10 5 40 0 3 24 8 0 0 16 0 0 0
// CHECK-NEXT: 11 5 40 0 3 24 8 0 0 16 0 0 0
// CHECK-NEXT: ArrayBuffer 64 0
// CHECK-NEXT: DataView 16 8 0 0 0 64
// CHECK-NEXT: Map 3 2 0
// CHECK-NEXT: Set 3 1 0
// CHECK-NEXT: other names undefined undefined undefined undefined undefined undefined undefined undefined undefined undefined
