/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Compile-time TDZ errors have the same location with IRGen and DirectBCGen:
// that of the expression that accesses the variable, which for a write is the
// operator, not the identifier.

// RUN: (! %hermes -O0 -Xes6-block-scoping -Xenable-tdz %s 2>&1) | %FileCheck %s
// RUN: (! %hermes -Od -Xes6-block-scoping -Xenable-tdz %s 2>&1) | %FileCheck %s

(function () {
  a;
// CHECK: :[[@LINE-1]]:3: error: TDZ violation: reading from uninitialized variable 'a'
  typeof b;
// CHECK: :[[@LINE-1]]:3: error: TDZ violation: reading from uninitialized variable 'b'
  c = 1;
// CHECK: :[[@LINE-1]]:5: error: TDZ violation: writing to uninitialized variable 'c'
  d += 1;
// CHECK: :[[@LINE-1]]:3: error: TDZ violation: reading from uninitialized variable 'd'
// CHECK: :[[@LINE-2]]:5: error: TDZ violation: writing to uninitialized variable 'd'
  e++;
// CHECK: :[[@LINE-1]]:3: error: TDZ violation: reading from uninitialized variable 'e'
// CHECK: :[[@LINE-2]]:4: error: TDZ violation: writing to uninitialized variable 'e'
  --f;
// CHECK: :[[@LINE-1]]:5: error: TDZ violation: reading from uninitialized variable 'f'
// CHECK: :[[@LINE-2]]:3: error: TDZ violation: writing to uninitialized variable 'f'
  [g] = [1];
// CHECK: :[[@LINE-1]]:7: error: TDZ violation: writing to uninitialized variable 'g'
  h = 2;
// CHECK: :[[@LINE-1]]:5: error: TDZ violation: writing to uninitialized variable 'h'
  if ("string" === typeof i);
// CHECK: :[[@LINE-1]]:20: error: TDZ violation: reading from uninitialized variable 'i'
  let a, b, c, d, e, f, g, h, i;
  return () => h;
})();
