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

// The implicit constructor of a derived class passes on all of its arguments, if
// the constructor that it calls can tell how many there are.

(function () {

class A {
  constructor(x?: number) {
    print('A', arguments.length, x);
  }
}
class B extends A {}
class C extends B {
  field: number = 1;
}
new B();
// CHECK: A 0 undefined
new B(1);
// CHECK-NEXT: A 1 1
new C();
// CHECK-NEXT: A 0 undefined
new C(1);
// CHECK-NEXT: A 1 1

const untypedB: any = B;
new untypedB();
// CHECK-NEXT: A 0 undefined
new untypedB(1, 2, 3);
// CHECK-NEXT: A 3 1

// In an arrow function.
class Arrow {
  constructor(x?: number) {
    const count = (): number => arguments.length;
    print('Arrow', count());
  }
}
class DerivedArrow extends Arrow {}
new DerivedArrow();
// CHECK-NEXT: Arrow 0

// An explicit constructor in between passes on what it wants.
class Explicit extends A {
  constructor(x: number, y: number) {
    super(x);
  }
}
class DerivedExplicit extends Explicit {}
new DerivedExplicit(5, 6);
// CHECK-NEXT: A 1 5

})();
