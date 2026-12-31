/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s
// RUN: printf 'export function f(): T;\nexport default function g(): U;' | %hermesc -transform-ts -commonjs -dump-transformed-ast -pretty-json - | %FileCheck --check-prefix=EXPORT --match-full-lines %s

function add(x: number, y: number): number;
function add(x: string, y: string): string;
function add(x: any, y: any): any {
  return x + y;
}
print(add(1, 2), add('a', 'b'), add.length);
// CHECK: 3 ab 2

// `this` is no parameter at runtime.
function getX(this: {x: number}, y: number): number {
  return this.x + y;
}
print(getX.call({x: 1}, 2), getX.length);
// CHECK-NEXT: 3 1

const obj = {
  x: 4,
  getX(this) { return this.x; },
  // JavaScript doesn't allow this comma.
  set y(
    y: number,
  ) { this.x = y; },
};
obj.y = obj.getX() + 1;
print(obj.getX());
// CHECK-NEXT: 5

function isString(x: unknown): x is string {
  return typeof x === 'string';
}
print(isString(''), isString(0));
// CHECK-NEXT: true false

// Nothing is left of an export without a body.
// EXPORT:   "body": []
