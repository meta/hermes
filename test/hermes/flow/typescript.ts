/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -parse-ts -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -parse-ts -O %s | %FileCheck --match-full-lines %s

'use strict';

// Typed programs in TypeScript, which is converted to Flow.

(function () {

// Private fields.
class Private {
  #typed: number = 1;
  #inferred = 2;
  readonly: string;
  #read(): number { return this.#typed + this.#inferred; }
  constructor() { this.readonly = 'r'; }
  sum(): number { return this.#read(); }
  static make(): Private { return new Private(); }
}
print(Private.make().sum());
// CHECK: 3

// A `this` parameter without a type.
class Receiver {
  x: number = 4;
  get4(this): number { return this.x; }
}
function second<T>(this, x: number, y: T): T { return y; }
print(new Receiver().get4(), second(1, 'b').length);
// CHECK-NEXT: 4 1
type ThisWithoutType = (this) => number;
const thisWithoutType: ThisWithoutType = () => 5;
const noThis: () => number = thisWithoutType;
print(noThis());
// CHECK-NEXT: 5

// Return types of all kinds of functions.
const expression = function (x: number): number { return x + 1; };
const arrow = (x: number): number => x + 2;
type Getter = () => number;
const nested = (x: number): Getter => (): number => x + 3;
print(expression(1), arrow(1), nested(1)());
// CHECK-NEXT: 2 3 4
// A parameter without a type in a function type is any.
type AnyParameter = (value, second?: number) => number;
const anyParameter: AnyParameter = (value: any, second?: number): number =>
  value.length;
print(anyParameter('string'), anyParameter([1]));
// CHECK-NEXT: 6 1

// Type parameters and arguments.
type List<T> = T[];
class Box<T> {
  value: T;
  constructor(value: T) { this.value = value; }
  get(): T { return this.value; }
}
class Derived extends Box<string> {
  constructor() { super('derived'); }
}
function identity<T>(x: T): T { return x; }
const list: List<number> = [5, 6];
const box: Box<number> = new Box<number>(7);
print(list.length, box.get() + 1, new Derived().get().length);
// CHECK-NEXT: 2 8 7
print(identity<number>(9), identity('inferred').length);
// CHECK-NEXT: 9 8

})();
