/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Cutting off all elements of an array frees its storage. Making the array even
// shorter must not allocate one: with a large length, that threw a RangeError.

"use strict";

var array = [];
array[4294967293] = 1;
array.length = 4294967293;
array.length = 4294967292;
print(array.length, Object.keys(array).length);
// CHECK: 4294967292 0

array = [];
array[4294967293] = 1;
print(array.pop(), array.pop(), array.pop(), array.length);
// CHECK-NEXT: 1 undefined undefined 4294967291

// The array can get elements again, before and after where they were.
array = [];
array[100] = 1;
array.length = 50;
array.length = 40;
array[3] = 7;
array[200] = 8;
print(array.length, Object.keys(array).join());
// CHECK-NEXT: 201 3,200
