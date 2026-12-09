/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Iterator.prototype.drop and take reject a finite limit above 2**53 - 1
// and close the iterator, but accept 2**53 - 1 and Infinity.

print('drop/take limit');
// CHECK-LABEL: drop/take limit

var closed = 0;
var iter = {
  __proto__: Iterator.prototype,
  next() {
    return {done: false, value: 1};
  },
  return() {
    closed++;
    return {};
  },
};

['drop', 'take'].forEach(function (name) {
  try {
    iter[name](2 ** 53);
  } catch (e) {
    print(name, e.name, closed);
  }
  iter[name](Number.MAX_SAFE_INTEGER);
  iter[name](Infinity);
  print(name, 'ok', closed);
});
// CHECK-NEXT: drop RangeError 1
// CHECK-NEXT: drop ok 1
// CHECK-NEXT: take RangeError 2
// CHECK-NEXT: take ok 2

print([...[1, 2, 3].values().drop(Infinity)].length);
// CHECK-NEXT: 0
print([...[1, 2, 3].values().take(Number.MAX_SAFE_INTEGER)].length);
// CHECK-NEXT: 3
