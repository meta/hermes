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

// With block scoping, a statement can create a scope. A pause at the start of
// the statement, before the scope exists, finds the variables around it.

function plain(param) {
  let local = 42;
  for (let item of [1]) {  // pause
    let capture = () => item;
  }
  for (let key in {a: 1}) {  // pause
    let capture = () => key;
  }
  with ({a: 1}) {  // pause
    let capture = () => a;
  }
}

function* generator(param) {
  let local = 43;
  for (let item of [1]) {  // pause
    let capture = () => item;
  }
  yield 1;
  for (let key in {a: 1}) {  // pause
    let capture = () => key;
  }
  yield 2;
  with ({a: 1}) {  // pause
    let capture = () => a;
  }
}

plain("plain");
for (let value of generator("generator")) {
}

// CHECK: Break on script load in global: {{.*}}
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:18:{{.*}}
// CHECK-NEXT: Set breakpoint 2 at {{.*}}:21:{{.*}}
// CHECK-NEXT: Set breakpoint 3 at {{.*}}:24:{{.*}}
// CHECK-NEXT: Set breakpoint 4 at {{.*}}:31:{{.*}}
// CHECK-NEXT: Set breakpoint 5 at {{.*}}:35:{{.*}}
// CHECK-NEXT: Set breakpoint 6 at {{.*}}:39:{{.*}}
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:18:{{.*}}
// CHECK-NEXT: plain 42
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:21:{{.*}}
// CHECK-NEXT: plain 42
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:24:{{.*}}
// CHECK-NEXT: plain 42
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:31:{{.*}}
// CHECK-NEXT: generator 43
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:35:{{.*}}
// CHECK-NEXT: generator 43
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:39:{{.*}}
// CHECK-NEXT: generator 43
// CHECK-NEXT: Continuing execution
