/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// TypedArray.prototype.set rejects a source of the other content type
// (BigInt vs Number) even when there is nothing to copy.

function copy(dst, src, offset) {
  try {
    dst.set(src, offset);
    return 'returned';
  } catch (e) {
    return e.name;
  }
}

print(copy(new Int8Array(1), new BigInt64Array(0)));
// CHECK: TypeError
print(copy(new BigInt64Array(1), new Int8Array(0)));
// CHECK-NEXT: TypeError
print(copy(new Int8Array(1), new BigInt64Array(1)));
// CHECK-NEXT: TypeError
print(copy(new Int8Array(1), new Uint8Array(0)));
// CHECK-NEXT: returned
print(copy(new BigUint64Array(1), new BigInt64Array(0)));
// CHECK-NEXT: returned

// Same buffer.
var b = new ArrayBuffer(8);
print(copy(new Int8Array(b), new BigInt64Array(b, 0, 0)));
// CHECK-NEXT: TypeError

// The length checks come before the content type check.
print(copy(new Int8Array(1), new BigInt64Array(2)));
// CHECK-NEXT: RangeError
print(copy(new Int8Array(1), new BigInt64Array(0), Infinity));
// CHECK-NEXT: RangeError
print(copy(new Int8Array(1), new BigInt64Array(0), 1));
// CHECK-NEXT: TypeError
