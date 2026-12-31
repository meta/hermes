/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping=false %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// `break` calls return() of the iterator and runs the finally block. This code
// is in the scope around the loop, also for the debugger, although the `break`
// is in other scopes.

function pause() {
  debugger;
}

function f(param) {
  let local = "local";
  let iterator = {
    [Symbol.iterator]() { return this; },
    next() { return {value: 1, done: false}; },
    return() { pause(); return {}; },
  };
  outer: for (;;) {
    try {
      for (let value of iterator) {
        with ({property: 1}) {
          let capture = () => property;
          break outer;
        }
      }
    } finally {
      pause();
    }
  }
}
f("param");

// CHECK: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 2
// CHECK-NEXT: param local
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: param local
// CHECK-NEXT: Continuing execution
