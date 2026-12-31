/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --break-at-start %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// A generator stores the scopes that it needs after a yield in its own scope.
// Pause at an object literal with its own scope in a loop, and after it.

function* generator(param) {
  for (let i = 0; i < 2; i++) {
    let local = 42 + i;
    let object = {method() { return super.x; }};
    yield local;
  }
}
for (let value of generator("param")) {
}

// CHECK: Break on script load in global: {{.*}}
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:19:{{.*}}
// CHECK-NEXT: Set breakpoint 2 at {{.*}}:20:{{.*}}
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:19:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:20:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:19:{{.*}}
// CHECK-NEXT: param 43 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:20:{{.*}}
// CHECK-NEXT: param 43 1
// CHECK-NEXT: Continuing execution
