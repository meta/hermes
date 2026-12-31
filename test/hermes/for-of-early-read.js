/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Without -Xenable-tdz, a default value that reads a variable before it is
// assigned gets undefined, not the value of the previous iteration.

for (let [a = b, b] of [[undefined, 1], [undefined, 2]])
  print("read", a, b);
// CHECK: read undefined 1
// CHECK-NEXT: read undefined 2

for (let [a = (() => b)(), b] of [[undefined, 1], [undefined, 2]])
  print("closure", a, b);
// CHECK-NEXT: closure undefined 1
// CHECK-NEXT: closure undefined 2

for (let {length: l = m, x: m = 5} in {a: 0, bb: 0})
  print("for-in", l, m);
// CHECK-NEXT: for-in 1 5
// CHECK-NEXT: for-in 2 5

for (let [a = a, b = a] of [[1], []])
  print("itself", a, b);
// CHECK-NEXT: itself 1 1
// CHECK-NEXT: itself undefined undefined

for (let {[typeof key]: a, key = 1} of [{undefined: 1}, {undefined: 2}])
  print("computed key", a, key);
// CHECK-NEXT: computed key 1 1
// CHECK-NEXT: computed key 2 1

for (let [{x: a = c, ...b}, , ...[c = a]] of [[{}, 0, 1], [{y: 2}, 0]])
  print("nested", a, b.y, c);
// CHECK-NEXT: nested undefined undefined 1
// CHECK-NEXT: nested undefined 2 undefined
