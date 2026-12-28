/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// An own `length` on an instance changes its class: reads of it see the
// own property; other instances keep the intrinsic value.

var u = new Uint8Array(4);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += u.length;
print(sum);

Object.defineProperty(u, "length", {value: 99});
var w = new Uint8Array(5);
Object.defineProperty(w, "length", {get() { return 7; }});
var v = new Uint8Array(2);
print(u.length, w.length, v.length);

// CHECK: 40
// CHECK-NEXT: 99 7 2
