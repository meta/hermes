/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s

// Types in parentheses.

class A { static B = 1; }
let types: [
  (number | string), (number & string), (| number | string),
  (string[]), (string[][])[], (A.B), (Array<string>), ([A, B]),
  ('a' | 'b'), (1 | 2), (true | null), (void | undefined), (this | null),
  (typeof A), (A extends A ? string : number),
  (new () => A), (new (x: number) => A)[], (<T>(x: T) => T), (() => void)[],
  ((number)), ((number | string)[]), (string), (A),
  ({x: number} | null), ({x, y}), ([A, A][]), ([A]), (keyof A), (readonly A[]),
  (unique symbol),
];
// Functions, whose first parameter can have more than a name and a type.
let functions: [
  (x?: number) => A, (x, y: number) => A, (this: A) => A, (this: A, x) => A,
  (x = 1) => A, ({x}) => A, ([x]: number[]) => A, (...x: number[]) => A,
  (readonly x: A) => A, (readonly static x: A) => A, (public export x: A) => A,
];
function strict() {
  'use strict';
  let f: (readonly static x: A) => A;
}
function parameter(x: (number | string), y?: (string | null)): (string | null) {
  return `${x} ${y}`;
}
const arrow = (x: number): (number | string) => x + 1;
const object = (x: number): ({x: number} | null) => ({x});
const curried = (x: number): (Function | null) =>
  (y: number): (number | null) => x + y;
print(parameter(1, 'a'), arrow(1), curried(1)(2), object(4).x);
// CHECK: 1 a 2 3 4
print(((x: any): (number | string)[] => [x])(3)[0]);
// CHECK-NEXT: 3
