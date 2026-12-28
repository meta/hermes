/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// An anonymous class named by a computed key reports errors at the class
// expression, not at the enclosing object literal or class field.

var k = 'K';
var notCtor = 1;

function printThrowSite(f) {
  try {
    f();
  } catch (e) {
    print(e.stack.split('\n')[1]);
  }
}

printThrowSite(function () {
  return {
    [k]:
        class extends notCtor {},
  };
});
// CHECK: {{.*}}computed-class-name-location.js:28:9)

printThrowSite(function () {
  class C {
    static [k] =
        class extends notCtor {};
  }
});
// CHECK-NEXT: {{.*}}computed-class-name-location.js:36:9)
