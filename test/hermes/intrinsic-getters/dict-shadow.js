/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// (d) A dictionary-mode per-kind prototype gains an own `length`: its
// instances see it; other kinds read through the getter.

// Put o in dictionary mode by adding and then deleting 100 properties, as
// IntrinsicGettersTest.cpp does (it checks the result with isDictionary()).
function toDictionary(o) {
  for (var i = 0; i < 100; ++i) o["p" + i] = i;
  for (var i = 0; i < 100; ++i) delete o["p" + i];
}

toDictionary(Int8Array.prototype);
var i8 = new Int8Array(3);
var u8 = new Uint8Array(4);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += i8.length;
print(sum);

Object.defineProperty(Int8Array.prototype, "length", {value: 7});
print(i8.length, u8.length);

// CHECK: 30
// CHECK-NEXT: 7 4
