/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// (c) A dictionary-mode holder: a flag update that keeps the getter keeps
// the class and bumps the epoch; the group revalidates as valid and reads
// stay fast (see dict-flags-stats.js).

// Put o in dictionary mode by adding and then deleting 100 properties, as
// IntrinsicGettersTest.cpp does (it checks the result with isDictionary()).
function toDictionary(o) {
  for (var i = 0; i < 100; ++i) o["p" + i] = i;
  for (var i = 0; i < 100; ++i) delete o["p" + i];
}

toDictionary(Map.prototype);
var m = new Map();
m.set(1, 1);
m.set(2, 2);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += m.size;
print(sum);

Object.defineProperty(Map.prototype, "size", {enumerable: true});
print(Object.getOwnPropertyDescriptor(Map.prototype, "size").enumerable);
sum = 0;
for (var i = 0; i < 10; ++i) sum += m.size;
print(sum);

// CHECK: 20
// CHECK-NEXT: true
// CHECK-NEXT: 20
