/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// An object literal in a loop has its own scope if a method may use `super`.
// Code evaluated in a paused frame still finds the variables around it, both
// while the literal is evaluated and in its methods.

function tap(value) {
  debugger;
  return value;
}

function f(param) {
  for (let i = 0; i < 1; i++) {
    let local = 42;
    let object = {
      __proto__: {x: "x of proto"},
      method() {
        debugger;
        return super.x;
      },
      property: tap(local),
    };
    print(object.method());
  }
}
f("param");

// CHECK: Break on 'debugger' statement in tap: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in method: {{.*}}
// CHECK-NEXT: Selected frame 0
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: x of proto
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: x of proto
