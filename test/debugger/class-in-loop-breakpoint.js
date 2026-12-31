/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --break-at-start %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --break-at-start -Od %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false --break-at-start %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false --break-at-start --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false --break-at-start -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// Pause at a class with its own scope in a loop, at functions that are created
// while it is evaluated, and after it.

function plain(param) {
  for (let i = 0; i < 2; i++) {
    let local = 42 + i;
    class Name { method() { return super.x; } }
    param += "!";
  }
}

function* generator(param) {
  for (let i = 0; i < 2; i++) {
    let local = 42 + i;
    class Name { method() { return super.x; } }
    yield local;
  }
}

function namedFunctions(param) {
  for (let i = 0; i < 1; i++) {
    let local = 42 + i;
    class Name extends (
      function superclass() { return superclass && Object; }
    )() {
      [(
        function key() { return key && "key"; }
      )()] = 1;
    }
  }
}

plain("param");
for (let value of generator("param")) {
}
namedFunctions("param");

// CHECK: Break on script load in global: {{.*}}
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:22:{{.*}}
// CHECK-NEXT: Set breakpoint 2 at {{.*}}:23:{{.*}}
// CHECK-NEXT: Set breakpoint 3 at {{.*}}:30:{{.*}}
// CHECK-NEXT: Set breakpoint 4 at {{.*}}:31:{{.*}}
// CHECK-NEXT: Set breakpoint 5 at {{.*}}:39:{{.*}}
// CHECK-NEXT: Set breakpoint 6 at {{.*}}:42:{{.*}}
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:22:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:23:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:22:{{.*}}
// CHECK-NEXT: param! 43 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in plain: {{.*}}:23:{{.*}}
// CHECK-NEXT: param! 43 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:30:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:31:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:30:{{.*}}
// CHECK-NEXT: param 43 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in generator: {{.*}}:31:{{.*}}
// CHECK-NEXT: param 43 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in namedFunctions: {{.*}}:39:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint {{.*}} in namedFunctions: {{.*}}:42:{{.*}}
// CHECK-NEXT: param 42 0
// CHECK-NEXT: Continuing execution
