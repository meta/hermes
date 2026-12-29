/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck --match-full-lines %s

'use strict';

// Arrays of the integer types i32 and u32, with literals as elements, and the
// methods of the library on them.

let i: i32 = 1;

let a: i32[] = [1, -2, i, -0];
let b: Array<u32> = [4294967295, ...[1, 2]];

let element = b[0];
// CHECK: Decl %d.{{[0-9]+}} 'element' Let : u32
let [fromPattern] = a;
// CHECK: Decl %d.{{[0-9]+}} 'fromPattern' Let : i32

a.push(i);
a.fill(5);
let index = a.indexOf(-2);
// CHECK: Decl %d.{{[0-9]+}} 'index' Let : number
// A type parameter that is inferred from a literal is a number.
let sum = a.reduce((x, y) => y, 0);
// CHECK: Decl %d.{{[0-9]+}} 'sum' Let : number
let mapped = a.map((x) => x)[0];
// CHECK: Decl %d.{{[0-9]+}} 'mapped' Let : i32
let mappedToU32 = a.map((x) => element)[0];
// CHECK: Decl %d.{{[0-9]+}} 'mappedToU32' Let : u32
let numbers: number[] = a.map<number>((x) => x);

// Without a type for the array, its literals become numbers before the types of
// the elements are combined.
let inferred = [i, 1][0];
// CHECK: Decl %d.{{[0-9]+}} 'inferred' Let : number

function rest(...r: i32[]): void {
  let first = r[0];
// CHECK: Decl %d.{{[0-9]+}} 'first' Let : i32
}
rest(1, -2, i);
