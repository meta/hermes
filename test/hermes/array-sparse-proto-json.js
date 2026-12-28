/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// Array.prototype becomes sparse inside JSON.stringify(), which has already
// checked that it has no elements. This has its own file, because
// Array.prototype must be dense when JSON.stringify() is called.

var isSparse = HermesInternal.isSparseArray;

var obj = {
  toJSON() {
    // A data element, so that becoming sparse is the only change of the hidden
    // class of Array.prototype.
    Object.defineProperty(Array.prototype, 1, {
      value: 42,
      writable: false,
      configurable: true
    });
    return "obj";
  }
};

print(JSON.stringify([0, , , 3]), isSparse(Array.prototype));
// CHECK: [0,null,null,3] false
print(JSON.stringify([obj, , , 3]), isSparse(Array.prototype));
// CHECK-NEXT: ["obj",42,null,3] true
print(JSON.stringify([0, , , 3]));
// CHECK-NEXT: [0,42,null,3]
delete Array.prototype[1];
print(JSON.stringify([0, , , 3]), isSparse(Array.prototype));
// CHECK-NEXT: [0,null,null,3] true
