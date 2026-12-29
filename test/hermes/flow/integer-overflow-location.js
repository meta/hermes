/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -Xcheck-integer-overflow -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xcheck-integer-overflow -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xcheck-integer-overflow -O0 -g1 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xcheck-integer-overflow -O -g1 -exec %s | %FileCheck --match-full-lines %s

// The error of an overflow has the location of the operator, also if there is a
// call before it, or none in the function.

'use strict';

(function () {

// Print the line and column of the first frame in this file.
function attempt(f: any, ...args): void {
  try {
    f(...args);
  } catch (e) {
    const frames: any = e.stack.split('\n').filter(
        (line: any): any => line.includes('.js:'));
    print(e.message, frames[0].match(/:(\d+:\d+)\)/)[1]);
  }
}

function add(i: i32): i32 {
  'noinline';
  let j: i32 = 1;
  String(j);
  j = i +
      j;
  return j;
}
function multiply(u: u32): u32 {
  'noinline';
  return u * 3;
}
function chain(i: i32): i32 {
  'noinline';
  return i - 1 - 2;
}
function negate(i: i32): i32 {
  'noinline';
  return -i;
}
function update(i: i32): i32 {
  'noinline';
  String(i);
  return ++i;
}
function assign(u: u32): u32 {
  'noinline';
  u -= 5;
  return u;
}
attempt(add, 2147483647);
attempt(multiply, 4294967295);
attempt(chain, -2147483647);
attempt(negate, -2147483648);
attempt(update, 2147483647);
attempt(assign, 1);

})();

// CHECK: Integer overflow 35:7
// CHECK-NEXT: Integer overflow 41:10
// CHECK-NEXT: Integer overflow 45:10
// CHECK-NEXT: Integer overflow 49:10
// CHECK-NEXT: Integer overflow 54:10
// CHECK-NEXT: Integer overflow 58:5

