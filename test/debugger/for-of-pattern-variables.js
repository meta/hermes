/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// While the pattern of a loop is evaluated, the variables that it didn't assign
// yet don't have the value of the previous iteration.

function pause() {
  debugger;
  return 0;
}

function run() {
  for (let [a = pause(), b] of [[undefined, 1], [undefined, 2]])
    print(a, b);
}
run();

// CHECK: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: undefined undefined
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: 0 1
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: undefined undefined
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: 0 2
