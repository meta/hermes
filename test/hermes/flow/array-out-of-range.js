/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// The error for an index that is out of range says whether it was a load or a
// store, for every type of the index. A store that fails changes nothing.

'use strict';

(function () {

const array: number[] = [10, 20];

function attempt(name: string, f: () => any): void {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name, e.message);
  }
}

function numberIndex(i: number): void {
  'noinline';
  attempt('number', () => array[i]);
  attempt('number', () => (array[i] = 5));
}
numberIndex(2);
numberIndex(-1);
numberIndex(0.5);
numberIndex(NaN);

function integerIndex(i: i32, u: u32): void {
  'noinline';
  attempt('i32', () => array[i]);
  attempt('i32', () => (array[i] = 5));
  attempt('u32', () => array[u]);
  attempt('u32', () => (array[u] = 5));
}
integerIndex(-1, 4294967295);

print(array.length, array[0], array[1]);

})();

// CHECK: number RangeError array load index out of range
// CHECK-NEXT: number RangeError array store index out of range
// CHECK-NEXT: number RangeError array load index out of range
// CHECK-NEXT: number RangeError array store index out of range
// CHECK-NEXT: number RangeError array load index out of range
// CHECK-NEXT: number RangeError array store index out of range
// CHECK-NEXT: number RangeError array load index out of range
// CHECK-NEXT: number RangeError array store index out of range

// CHECK-NEXT: i32 RangeError array load index out of range
// CHECK-NEXT: i32 RangeError array store index out of range
// CHECK-NEXT: u32 RangeError array load index out of range
// CHECK-NEXT: u32 RangeError array store index out of range

// CHECK-NEXT: 2 10 20

