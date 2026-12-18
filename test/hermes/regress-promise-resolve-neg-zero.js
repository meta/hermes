/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xmicrotask-queue %s | %FileCheck --match-full-lines %s

// Promise.resolve must keep the sign of -0.

Promise.resolve(-0).then(function (v) {
  print('resolve(-0):', Object.is(v, -0));
});
Promise.resolve(0).then(function (v) {
  print('resolve(0):', Object.is(v, 0));
});
// CHECK: resolve(-0): true
// CHECK-NEXT: resolve(0): true
