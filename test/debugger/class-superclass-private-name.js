/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// While the superclass is evaluated, the private names of the class don't exist
// yet.

function pause() {
  debugger;
}

class Outer {
  #name = "outer";
  method() {
    for (let i = 0; i < 1; i++)
      (class extends (pause(), Object) { #name = "inner"; });
    (class extends (pause(), Object) { #name = "inner"; });
  }
}
new Outer().method();

// CHECK: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: outer
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: outer
// CHECK-NEXT: Continuing execution
