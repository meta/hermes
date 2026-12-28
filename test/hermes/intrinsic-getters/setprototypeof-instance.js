/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Object.setPrototypeOf on an instance changes its class: the read uses the
// new prototype's getter; other instances keep the intrinsic value.

var u = new Uint8Array(4);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

Object.setPrototypeOf(u, {get length() { return 99; }});
var v = new Uint8Array(3);
print(u.length, v.length);

// CHECK: 40
// CHECK-NEXT: 99 3
