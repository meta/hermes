/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Map.prototype.size's getter installed on Set.prototype as `size` (an
// in-place redefinition): Set reads throw the Map getter's TypeError, as
// without the fast path; Map reads are unaffected.

var s = new Set();
s.add(1);
s.add(2);
var sum = 0;
for (var i = 0; i < 10; ++i) sum += s.size;
print(sum);

var mapSize = Object.getOwnPropertyDescriptor(Map.prototype, "size").get;
Object.defineProperty(Set.prototype, "size", {get: mapSize});
try {
  print(s.size);
} catch (e) {
  print(e.name + ": " + e.message);
}
var m = new Map();
print(m.size);

// CHECK: 20
// CHECK-NEXT: TypeError: Non-Map object called on Map.prototype.size
// CHECK-NEXT: 0
