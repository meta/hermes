/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// A closure that is created in the head of a loop is copied to the scope of each
// iteration, but it keeps the scope of the head. The optimizer must not run it
// in the scope of an iteration.

(function () {
  let getters = [];
  let f;
  for (let a = 0, fn = (f = () => a), _ = typeof f; a < 3; a++) {
    getters.push(() => fn());
  }
  print(getters.map(g => g()).join());
})();
// CHECK: 0,0,0

(function () {
  let getters = [];
  for (let a = 0, get = () => a, inc = () => ++a; a < 3; a++) {
    inc();
    getters.push(() => get() + ":" + a);
  }
  print(getters.map(g => g()).join());
})();
// CHECK-NEXT: 3:0,3:1,3:2
