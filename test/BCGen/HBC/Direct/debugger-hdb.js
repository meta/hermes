/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: debugger
// RUN: %hdb -Xdirect-hbc %s < %s.debug | %FileCheck %s

function outer(base) {
  let factor = 3;
  function compute(n) {
    let total = base;
    debugger;
    for (var i = 0; i < n; ++i) {
      total += factor;
    }
    return total;
  }
  return compute(2);
}

print('result:', outer(10));

// CHECK: Break on 'debugger' statement in compute: {{.*}}:15:5
// CHECK-NEXT: this = undefined
// CHECK-NEXT: 0: n = 2
// CHECK-NEXT: 0: total = 10
// CHECK-NEXT: 0: i = undefined
// CHECK-NEXT: 1: base = 10
// CHECK-NEXT: 1: factor = 3
// CHECK-NEXT: 1: compute = function compute(a0) { [bytecode] }
// CHECK-NEXT: 13
// CHECK-NEXT: 15
// CHECK-NEXT: Stepped to compute: {{.*}}:16:16
// CHECK-NEXT: Stepped to compute: {{.*}}:17:7
// CHECK-NEXT: Stepped to compute: {{.*}}:16:30
// CHECK-NEXT: Stepped to compute: {{.*}}:17:7
// CHECK-NEXT: Stepped to compute: {{.*}}:16:30
// CHECK-NEXT: Stepped to compute: {{.*}}:19:12
// CHECK-NEXT: 20
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: result: 20
