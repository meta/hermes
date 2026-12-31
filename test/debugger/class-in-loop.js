/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb -Od %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// A class in a loop has its own scope. Code evaluated in a paused frame finds
// the variables around it, both while the class is evaluated and in its
// methods.

function tap(value) {
  debugger;
  return value;
}

function f(param) {
  for (let i = 0; i < 1; i++) {
    let local = 42;
    class Name extends tap(Object) {
      #field = "private";
      [tap("key")] = tap("value");
      method() {
        debugger;
        return this.#field;
      }
    }
    print(new Name().method());
  }
}
f("param");

// The superclass.
// CHECK: Break on 'debugger' statement in tap: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: Continuing execution
// The computed key.
// CHECK-NEXT: Break on 'debugger' statement in tap: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: Continuing execution
// The value of the field.
// CHECK-NEXT: Break on 'debugger' statement in tap: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: Name
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in method: {{.*}}
// CHECK-NEXT: Selected frame 0
// CHECK-NEXT: 42
// CHECK-NEXT: param
// CHECK-NEXT: Name
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: private
