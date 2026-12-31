/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --break-at-start --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start --Xes6-block-scoping -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// With block scoping, a `for` loop with a closure in its condition or update
// creates a scope at the start of each iteration. Step through such loops: the
// debugger must not show the initial value of the variable in a later iteration.

function plain() {
  for (let i = 0; (() => i)() < 2; i++) {
    print("body", i);
  }
  for (let i = 5; i < 7; (() => i++)()) {
    print("body", i);
  }
}

function* generator() {
  for (let i = 0; (() => i)() < 2; i++) {
    print("generator", i);
    yield i;
  }
}

plain();
for (let value of generator()) {
}

// CHECK: Break on script load in global: {{.*}}
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:18:{{.*}}
// CHECK-NEXT: Set breakpoint 2 at {{.*}}:28:{{.*}}
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint 1 in plain: {{.*}}:18:{{.*}}
// CHECK-NEXT: none
// CHECK-NEXT: Stepped to plain: {{.*}}:18:{{.*}}
// CHECK-NEXT: none
// CHECK-NEXT: Stepped to plain: {{.*}}:19:{{.*}}
// CHECK-NEXT: 0
// CHECK-NEXT: body 0
// CHECK-NEXT: Stepped to plain: {{.*}}:18:{{.*}}
// CHECK-NEXT: 0
// CHECK-NEXT: Stepped to plain: {{.*}}:19:{{.*}}
// CHECK-NEXT: 1
// CHECK-NEXT: body 1
// CHECK-NEXT: Stepped to plain: {{.*}}:18:{{.*}}
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to plain: {{.*}}:21:{{.*}}
// CHECK-NEXT: none
// CHECK-NEXT: Stepped to plain: {{.*}}:21:{{.*}}
// CHECK-NEXT: none
// CHECK-NEXT: Stepped to plain: {{.*}}:22:{{.*}}
// CHECK-NEXT: 5
// CHECK-NEXT: body 5
// CHECK-NEXT: Stepped to plain: {{.*}}:21:{{.*}}
// CHECK-NEXT: 5
// CHECK-NEXT: Stepped to plain: {{.*}}:22:{{.*}}
// CHECK-NEXT: 6
// CHECK-NEXT: body 6
// CHECK-NEXT: Stepped to plain: {{.*}}:21:{{.*}}
// CHECK-NEXT: 6
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint 2 in generator: {{.*}}:28:{{.*}}
// CHECK-NEXT: 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: generator 0
// CHECK-NEXT: Break on breakpoint 2 in generator: {{.*}}:28:{{.*}}
// CHECK-NEXT: 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: generator 1
