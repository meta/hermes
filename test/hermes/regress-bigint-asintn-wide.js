/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -non-strict -O %s | %FileCheck %s
// RUN: %hermes -non-strict -O0 %s | %FileCheck %s

function typeAndValue(v) {
    return `${typeof v} ${v}`
}

// A bit width at or above 2^32 keeps every bit of a small operand, so asIntN
// returns the operand unchanged. The result size used to be computed from the
// low 32 bits of the width, under-sizing the result and raising a spurious
// RangeError.
print(typeAndValue(BigInt.asIntN(4294967296, 5n)));
// CHECK: bigint 5

print(typeAndValue(BigInt.asIntN(4294967296, -5n)));
// CHECK: bigint -5

print(typeAndValue(BigInt.asIntN(4294967360, 2n ** 100n)));
// CHECK: bigint 1267650600228229401496703205376

print(typeAndValue(BigInt.asIntN(1099511627776, -(2n ** 100n))));
// CHECK: bigint -1267650600228229401496703205376
