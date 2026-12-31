/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xenable-tdz -test262 -O0 %s 2>/dev/null | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -test262 -O %s 2>/dev/null | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -test262 -O0 -Xg3 -Xes6-block-scoping %s 2>/dev/null | %FileCheck --match-full-lines %s
// RUN: %shermes -Xenable-tdz -test262 -O -exec %s 2>/dev/null | %FileCheck --match-full-lines %s

// A finally block is compiled once for each way to leave the try block. All
// copies must check for reads before the declaration. With -test262, the
// compiler only warns about those that it can prove.

function block(early) {
  try {
    if (early) return;
  } finally {
    try {
      print(x);
      let x = 1;
    } catch (e) {
      print("block", early, e.name);
    }
  }
}
block(true);
block(false);
// CHECK: block true ReferenceError
// CHECK-NEXT: block false ReferenceError

function loop(early) {
  try {
    if (early) return;
  } finally {
    for (let i = (i, 0); ; ) {
      (() => i);
      print("no error");
      break;
    }
  }
}
for (const early of [true, false]) {
  try {
    loop(early);
  } catch (e) {
    print("loop", early, e.name);
  }
}
// CHECK-NEXT: loop true ReferenceError
// CHECK-NEXT: loop false ReferenceError
