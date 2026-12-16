/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -dump-ra %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// The latch MOVs of the any-typed loop phi `p` and of the number-typed exit
// phi `out` both copy `+step()`, so coalescing may try to merge the interval
// of `p` into the one of `out`. A merged interval gets the register class of
// its root, and a Number or NonPtr register cannot hold the object from
// `make()`.

function f(enter, box, make, step, again) {
  let out = 0;
  if (enter) {
    let p = make();
    do {
      box.value = p;
      p = +step();
      out = p;
    } while (again());
  }
  return out;
}

// CHECK-LABEL: function f(enter: any, box: any, make: any, step: any, again: any): number
// CHECK-NOT: {{.*[{]np?[0-9]+[}].*[(]:any[)].*}}
// CHECK: function_end

var box = {};
print(f(true, box, () => ({x: 1}), () => 3, () => false), box.value.x);
// EXEC: 3 1
