/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// If the body of a loop has a closure, the body and the head of the loop can
// have different variables. The debugger must find those of the head there.

function pause(value) {
  debugger;
  return value;
}

function condition(param) {
  let local = "local";
  for (let i = 7, j = 0; pause(j < 2); j++) {
    (() => i)();
    i++;
  }
}

function init(param) {
  for (let i = 5, j = pause(0); j < 1; j++) {
    (() => i)();
  }
}

function update(param) {
  for (let i = 3; i < 5; pause(i), i++) {
    (() => i)();
  }
}

function* generator(param) {
  for (let i = 1; pause(i < 2); i++) {
    yield () => i;
  }
}

condition("condition");
init("init");
update("update");
for (let f of generator("generator")) {
}

// CHECK: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: condition local 7 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: condition local 8 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: condition local 9 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: init 5
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: update 3
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: update 4
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: generator 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: generator 2
// CHECK-NEXT: Continuing execution
