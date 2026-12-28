/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// Array.prototype, which has a hidden class of its own (a single-owner class),
// is frozen before anything else is done with it. Fails if freezing loses a
// method, or leaves the object extensible or a method writable or configurable.

function main() {
  Object.freeze(Array.prototype);
  print([1, 2].map(x => x + 1).join());

  function add(o) {
    "use strict";
    o.zzz = 1;
  }
  try {
    add(Array.prototype);
    print("no error");
  } catch (e) {
    print(e.name, e.message);
  }
  const d = Object.getOwnPropertyDescriptor(Array.prototype, "push");
  print(d.value === [].push, d.writable, d.enumerable, d.configurable);
  print(Object.isFrozen(Array.prototype));
}
main();

// CHECK-LABEL: 2,3
// CHECK-NEXT: TypeError Cannot add new property 'zzz'
// CHECK-NEXT: true false false false
// CHECK-NEXT: true
