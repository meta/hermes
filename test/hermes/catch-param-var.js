/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s

// A `var` with the name of a simple catch parameter is allowed. A function with
// the same name, promoted from another block, used to cause a redeclaration
// error.

function before() {
  {
    function x() {}
  }
  try {
    throw 1;
  } catch (x) {
    var x = 2;
    print(x);
  }
  print(typeof x);
}
before();
// CHECK: 2
// CHECK-NEXT: function

function after() {
  try {
    throw 1;
  } catch (x) {
    for (var x = 3; x < 4; ++x);
    print(x);
  }
  print(typeof x);
  {
    function x() {}
  }
  print(typeof x);
}
after();
// CHECK-NEXT: 4
// CHECK-NEXT: undefined
// CHECK-NEXT: function

function nested() {
  {
    function x() {}
  }
  try {
    throw 1;
  } catch (x) {
    try {
      throw 2;
    } catch (x) {
      var x = 3;
      print(x);
    }
    print(x);
  }
  print(typeof x);
}
nested();
// CHECK-NEXT: 3
// CHECK-NEXT: 1
// CHECK-NEXT: function
