/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O %s | %FileCheck --match-full-lines %s

// The length of a tuple is a constant, but the tuple is still evaluated.

'use strict';

let pair: [number, string] = [1, 'a'];
let empty: [] = [];
let len: number = pair.length;
print(len, empty.length, pair.length + 1);
// CHECK-LABEL: 2 0 3

function getTuple(): [number, string, boolean] {
  print('getTuple');
  return [1, 'a', true];
}
print(getTuple().length);
// CHECK-NEXT: getTuple
// CHECK-NEXT: 3
getTuple().length;
// CHECK-NEXT: getTuple

function throwing(): [number] {
  throw new Error('throwing');
}
try {
  throwing().length;
} catch (e) {
  print(e.message);
}
// CHECK-NEXT: throwing

// The cast from a nullable tuple is still checked.
function lengthOfNullable(x: ?[number]): number {
  return x.length;
}
print(lengthOfNullable(([1]: [number])));
// CHECK-NEXT: 1
try {
  lengthOfNullable(null);
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

// So is the initialization of a class field.
class C {
  t: [number, number];
  length(): number {
    return this.t.length;
  }
}
let c: C = new C();
try {
  c.length();
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: ReferenceError
c.t = [1, 2];
print(c.length());
// CHECK-NEXT: 2
