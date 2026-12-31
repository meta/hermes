/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// The name of a function expression is visible in the function, but not in the
// function around it, where another variable can have the same name.

function outer(param) {
  let self = "outer self";
  let f = function self(value) {
    debugger;
    return value;
  };
  f(1);
  debugger;
  for (let i = 0; i < 2; i++) {
    let g = function named(value) {
      debugger;
      return () => named;
    };
    g(i);
  }
  let gen = function* genName() {
    debugger;
    yield genName;
    debugger;
  };
  for (let x of gen()) {
  }
}
outer("param");

// CHECK: Break on 'debugger' statement in self: {{.*}}
// CHECK-NEXT: function self param 1
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: outer self param
// CHECK-NEXT: Selected frame 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in outer: {{.*}}
// CHECK-NEXT: outer self param
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in named: {{.*}}
// CHECK-NEXT: named 0 outer self param
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in named: {{.*}}
// CHECK-NEXT: named 1 outer self param
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in genName: {{.*}}
// CHECK-NEXT: genName outer self param
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in genName: {{.*}}
// CHECK-NEXT: genName outer self param
// CHECK-NEXT: Continuing execution
