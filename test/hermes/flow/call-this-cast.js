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

'use strict';

// The 'this' that f.call(x) and $SHBuiltin.call(f, x) pass is cast to the type
// that the function declares, like the other arguments.

(function () {

function number(this: number): number { return this + 1; }
function optional(this: ?number): string {
  return this == null ? 'none' : 'number';
}
class A {
  x: number;
  constructor(x: number) { this.x = x; }
}
function field(this: A): number { return this.x; }
function untyped(this: any): string { return typeof this; }

function test(name: string, f: () => mixed): void {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name);
  }
}

let five: any = 5;
let string: any = 'five';
let object: any = {x: 1};
let a: any = new A(3);
let nullable: ?number = 7;
let empty: ?number = null;

test('number', () => number.call(five));
// CHECK: number 6
test('string', () => number.call(string));
// CHECK-NEXT: string TypeError
test('nullable', () => number.call(nullable));
// CHECK-NEXT: nullable 8
test('null', () => number.call(empty));
// CHECK-NEXT: null TypeError
test('to nullable', () => optional.call(five));
// CHECK-NEXT: to nullable number
test('null to nullable', () => optional.call(empty));
// CHECK-NEXT: null to nullable none
test('string to nullable', () => optional.call(string));
// CHECK-NEXT: string to nullable TypeError
test('class', () => field.call(a));
// CHECK-NEXT: class 3
test('string to class', () => field.call(string));
// CHECK-NEXT: string to class TypeError
test('any', () => untyped.call(string));
// CHECK-NEXT: any string

test('builtin number', () => $SHBuiltin.call(number, five));
// CHECK-NEXT: builtin number 6
test('builtin string', () => $SHBuiltin.call(number, string));
// CHECK-NEXT: builtin string TypeError
test('builtin nullable', () => $SHBuiltin.call(number, nullable));
// CHECK-NEXT: builtin nullable 8
test('builtin null', () => $SHBuiltin.call(number, empty));
// CHECK-NEXT: builtin null TypeError
test('builtin string to class', () => $SHBuiltin.call(field, string));
// CHECK-NEXT: builtin string to class TypeError

// The cast is done before the other arguments are evaluated.
function two(this: number, x: number): number { return this + x; }
test('order', () => two.call(string, (print('not evaluated'), 1)));
// CHECK-NEXT: order TypeError

})();
