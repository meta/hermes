/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -exec -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -exec -O %s | %FileCheck --match-full-lines %s

// Members of typed classes used as the tag of a template. Final and private
// methods, statics and getters are not properties of an object, so the tag must
// be loaded like the callee of a call.

"use strict";

class A {
  x: number;
  field: any;
  #privateField: any;
  constructor(x: number) {
    this.x = x;
    this.field = function (strings) {
      return `field ${this.x} ${strings[0]}`;
    };
    this.#privateField = this.field;
  }
  method(strings: any): any {
    return `A.method ${this.x} ${strings[0]}`;
  }
  @Hermes.final finalMethod(strings: any): any {
    return `A.finalMethod ${this.x} ${strings[0]}`;
  }
  #privateMethod(strings: any): any {
    return `A.#privateMethod ${this.x} ${strings[0]}`;
  }
  @Hermes.final get getter(): any {
    return this.field;
  }
  static staticMethod(strings: any): any {
    return `A.staticMethod ${strings[0]}`;
  }
  testPrivate(): void {
    print(this.#privateField`a`);
    print(this.#privateMethod`b`);
  }
}

class B extends A {
  constructor(x: number) {
    super(x);
  }
  method(strings: any): any {
    return `B.method ${this.x} ${strings[0]}`;
  }
  testSuper(): void {
    print(super.method`c`);
    print(super.finalMethod`d`);
    print(super.getter`e`);
    print(super.field`f`);
    print((() => super.method`g`)());
  }
  static testSuper(): void {
    print(super.staticMethod`h`);
  }
}

print("typed tags");
// CHECK-LABEL: typed tags
var b: B = new B(3);
b.testPrivate();
// CHECK-NEXT: field 3 a
// CHECK-NEXT: A.#privateMethod 3 b
b.testSuper();
// CHECK-NEXT: A.method 3 c
// CHECK-NEXT: A.finalMethod 3 d
// CHECK-NEXT: field 3 e
// CHECK-NEXT: field 3 f
// CHECK-NEXT: A.method 3 g
B.testSuper();
// CHECK-NEXT: A.staticMethod h
print(b.method`i`);
// CHECK-NEXT: B.method 3 i
print(b.finalMethod`j`);
// CHECK-NEXT: A.finalMethod 3 j
print(b.getter`k`);
// CHECK-NEXT: field 3 k
print(A.staticMethod`l`);
// CHECK-NEXT: A.staticMethod l
