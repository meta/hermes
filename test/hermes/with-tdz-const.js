/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xenable-tdz -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -Od -lazy %s | %FileCheck --match-full-lines %s

// Accesses to uninitialized and constant variables which are compile-time
// errors otherwise are only errors at runtime if a `with` is in between.

function tdz(o) {
  with (o) {
    print(x);
    x = 2;
  }
  let x = 1;
  return x;
}
function constant(o) {
  const c = 1;
  with (o) {
    c = 2;
  }
  return c;
}
function both(o) {
  with (o) {
    c = 2;
  }
  const c = 1;
  return c;
}
[tdz, constant, both].forEach(function (f) {
  var o = {x: 10, c: 10};
  print(f(o), JSON.stringify(o));
  try {
    f({});
  } catch (e) {
    print(e.name);
  }
});

// CHECK: 10
// CHECK-NEXT: 1 {"x":2,"c":10}
// CHECK-NEXT: ReferenceError
// CHECK-NEXT: 1 {"x":10,"c":2}
// CHECK-NEXT: TypeError
// CHECK-NEXT: 1 {"x":10,"c":2}
// CHECK-NEXT: ReferenceError
