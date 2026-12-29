/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// A union of an integer type and `c_ptr` holds JavaScript numbers, so a literal
// in it stays as it is, also -0.

'use strict';

(function () {

type Handle = u32 | c_ptr;

function make(c: boolean): Handle {
  return c ? -0 : 5;
}
function direct(): Handle {
  return -0;
}
let handle: Handle = -0;
print(make(false), 1 / (make(true): any), 1 / (direct(): any));
// CHECK: 5 -Infinity -Infinity
print(1 / (handle: any));
// CHECK-NEXT: -Infinity
handle = 4294967295;
print(handle);
// CHECK-NEXT: 4294967295
handle = $SHBuiltin.c_null();
print(handle);
// CHECK-NEXT: 0
let nullable: ?Handle = -0;
print(1 / (nullable: any));
// CHECK-NEXT: -Infinity

// Without the pointer it is an integer.
let integer: ?u32 = -0;
print(1 / (integer: any));
// CHECK-NEXT: Infinity

})();
