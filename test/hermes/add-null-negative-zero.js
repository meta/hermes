/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// `null` coerces to +0, and +0 + -0 is +0, so the sum is never -0, whether
// or not the optimizer folds it.

print(Object.is(null + -0, 0), Object.is(-0 + null, 0));
// CHECK: true true
print(1 / (null + -0), 1 / (-0 + null));
// CHECK-NEXT: Infinity Infinity
print(null + 0, null + 5, 5 + null, null + NaN, null + -Infinity);
// CHECK-NEXT: 0 5 5 NaN -Infinity
