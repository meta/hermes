/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -g1 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -g1 -exec %s | %FileCheck --match-full-lines %s

// The error of a checked cast has the location of the cast, also if there is a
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

function assignment(x: any): number {
  'noinline';
  let n: number = 1;
  String(n);
  n = x;
  return n;
}
function result(x: any): string {
  'noinline';
  return (x: string);
}
function integer(x: any): i32 {
  'noinline';
  let i: i32 = 1;
  String(i);
  i = x + 0;
  return i;
}
function fromNumber(n: number): u32 {
  'noinline';
  return (n: u32);
}
function fromInteger(i: i32): u32 {
  'noinline';
  return (i: u32);
}
function pattern(o: any): u32 {
  'noinline';
  let u: u32;
  let n: number;
  String(o);
  ({n,
    u} = o);
  return u;
}
attempt(assignment, 's');
attempt(result, 1);
attempt(integer, 's');
attempt(integer, 0.5);
attempt(fromNumber, -1);
attempt(fromInteger, -1);
attempt(pattern, {n: 's', u: 5});
attempt(pattern, {n: 5, u: 0.5});

})();

// CHECK: Checked cast failed 35:7
// CHECK-NEXT: Checked cast failed 40:10
// CHECK-NEXT: Checked cast failed 46:7
// CHECK-NEXT: Checked cast failed 46:7
// CHECK-NEXT: Checked cast failed 51:10
// CHECK-NEXT: Checked cast failed 55:10
// CHECK-NEXT: Checked cast failed 62:5
// CHECK-NEXT: Checked cast failed 63:5

