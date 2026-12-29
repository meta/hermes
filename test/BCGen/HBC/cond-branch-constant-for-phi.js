/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-bytecode %s | %FileCheck --match-full-lines %s

// The constants that go into the phis after a branch are loaded before it. The
// comparison and the branch are one instruction nevertheless.

// CHECK-LABEL:Function<onePhi>{{.*}}
// CHECK:    LoadConstUInt8    r{{[0-9]+}}, 5
// CHECK-NOT:{{.*}}JmpFalse{{.*}}
// CHECK:    JNotLess{{.*}}
// CHECK-NOT:{{.*}}JmpFalse{{.*}}
function onePhi(a, b, f) {
  var res = 5;
  if (a < b)
    res = f();
  return res;
}

// CHECK-LABEL:Function<twoPhis>{{.*}}
// CHECK:    LoadConstUInt8    r{{[0-9]+}}, 5
// CHECK-NOT:{{.*}}JmpFalse{{.*}}
// CHECK:    JNotGreaterEqual{{.*}}
// CHECK-NOT:{{.*}}JmpFalse{{.*}}
function twoPhis(a, b, f) {
  var x = 5, y = "s";
  if (a >= b) {
    x = f();
    y = f();
  }
  return [x, y];
}

// A load between the two has to come after the comparison, which can call any
// function.
// CHECK-LABEL:Function<load>{{.*}}
// CHECK:    Less {{.*}}
// CHECK:    GetById{{.*}}
// CHECK:    JmpFalse{{.*}}
function load(a, b, o, f) {
  var less = a < b;
  var x = o.x;
  if (less)
    f();
  return x;
}
