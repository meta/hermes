/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// A subclass instance's parent is the subclass prototype, not one of the
// root classes: its reads call the getter (correct, only slower).

class X extends Uint8Array {}
var x = new X(5);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += x.length;
print(sum);

var u = new Uint8Array(2);
sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

// CHECK: 50
// CHECK-NEXT: 20
