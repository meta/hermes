/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -O %s | %FileCheck %s --match-full-lines

// A `/` after a class expression is a division.

var g = 1;
var A = class { static valueOf() { return 8; } } / 2;
print(A);
// CHECK: 4

A = class { static valueOf() { return 8; } }
/2/g;
print(A);
// CHECK-NEXT: 4

// After a declaration, it starts a regular expression.
class B {}
/2/g.test('2') && print('regexp');
// CHECK-NEXT: regexp

// No operator can follow the body of an arrow function either.
var f = () => {}
/2/g.test('2') && print('regexp after arrow');
// CHECK-NEXT: regexp after arrow
