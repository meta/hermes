/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -script -dump-sema %s | %FileCheck --match-full-lines %s

// A program can declare its own types with the names of the integer types, at
// the top level too, and in a script.

type i32 = string;
class u32 {}

let a: i32 = 'a';
// CHECK: Decl %d.{{[0-9]+}} 'a' Let : string
let b: u32 = new u32();
// CHECK: Decl %d.{{[0-9]+}} 'b' Let : %class.{{[0-9]+}}

function param<i32>(x: i32): i32 {
  return x;
}
let c = param(true);
// CHECK: Decl %d.{{[0-9]+}} 'c' Let : boolean

function inner(): void {
  type u32<T> = [T];
  let d: u32<boolean> = [true];
// CHECK: Decl %d.{{[0-9]+}} 'd' Let : %tuple.{{[0-9]+}}
}
