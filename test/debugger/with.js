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

// Code evaluated in a paused frame finds the objects of enclosing `with`
// statements, also those in enclosing functions.

function f(o, y) {
  with (o) {
    debugger;
    (function (z) {
      debugger;
      print(x, z);
    })(y);
  }
}
f({x: 1}, 2);

// CHECK: Break on 'debugger' statement in f: {{.*}}
// CHECK-NEXT: 1
// CHECK-NEXT: 2
// CHECK-NEXT: 10
// CHECK-NEXT: 10
// CHECK-NEXT: this = undefined
// CHECK-NEXT: {{.*}} o = [object Object]
// CHECK-NEXT: {{.*}} y = 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in anonymous: {{.*}}
// CHECK-NEXT: 10
// CHECK-NEXT: 20
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: 20 2
