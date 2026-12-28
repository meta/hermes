/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// A detached buffer: a typed array reads 0 for all three names, the
// ArrayBuffer's byteLength is 0, and the DataView getters throw TypeError.

var buf = new ArrayBuffer(16);
var u = new Uint16Array(buf, 4, 3);
var dv = new DataView(buf, 2, 8);
print(u.length, u.byteLength, u.byteOffset, buf.byteLength,
      dv.byteLength, dv.byteOffset);

HermesInternal.detachArrayBuffer(buf);
print(u.length, u.byteLength, u.byteOffset, buf.byteLength);
try {
  print(dv.byteLength);
} catch (e) {
  print(e.name + ": " + e.message);
}
try {
  print(dv.byteOffset);
} catch (e) {
  print(e.name + ": " + e.message);
}

// CHECK: 3 6 4 16 8 2
// CHECK-NEXT: 0 0 0 0
// CHECK-NEXT: TypeError: DataView.prototype.byteLength called on a detached ArrayBuffer
// CHECK-NEXT: TypeError: DataView.prototype.byteOffset called on a detached ArrayBuffer
