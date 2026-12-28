/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// (a) A dictionary-mode holder: replacing Map.prototype.size's getter in
// place keeps the class; the next read sees the new getter.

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

Object.defineProperty(Map.prototype, "size", {get() { return 5; }});
print(m.size);

// CHECK: 20
// CHECK-NEXT: 5
