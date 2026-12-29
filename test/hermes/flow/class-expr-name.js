/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec %s | %FileCheck --match-full-lines %s

'use strict';

// The name of a class expression is a type in all of the class.

class Base { base: number = 5; }
type Hidden = number;

(function (): void {

const List = class Node {
  value: number = 1;
  next: ?Node = null;
  all: Node[] = [];
  callback: (node: Node) => Node = (node: Node): Node => node;
  self(): Node { return this; }
  append(node: Node): Node {
    this.next = node;
    return node;
  }
  create(): Node { return new Node(); }
};
const first = new List();
const second = first.create();
second.value = 2;
print(first.self().value, first.append(second).value, first.next === second);
// CHECK: 1 2 true
print(first.callback(second).value, first.all.length);
// CHECK-NEXT: 2 0

const Derived = class Name extends Base { self(): Name { return this; } };
print(new Derived().self().base);
// CHECK-NEXT: 5

// It hides an outer type, but only in the class.
const Hiding = class Hidden { self(): Hidden { return this; } };
const hidden: Hidden = 3;
print(new Hiding().self() instanceof Hiding, hidden);
// CHECK-NEXT: true 3

})();
