/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O %s | %FileCheck --match-full-lines %s

// A field with neither a type annotation nor an initializer has type 'any' and
// starts out undefined.

'use strict';

class A {
  x;
  static s;
  #p;
  static #q;

  getP(): any {
    return this.#p;
  }
  setP(v: any): void {
    this.#p = v;
  }
  static getQ(): any {
    return A.#q;
  }
  static setQ(v: any): void {
    A.#q = v;
  }
}

print('instance');
// CHECK-LABEL: instance
const a: A = new A();
print(a.x);
// CHECK-NEXT: undefined
a.x = 1;
// A field of type 'mixed' could not be read into a number, and one of type
// 'number' could not take the string below.
const n: number = a.x;
print(n);
// CHECK-NEXT: 1
a.x = 'one';
print(a.x);
// CHECK-NEXT: one

print('static');
// CHECK-LABEL: static
print(A.s);
// CHECK-NEXT: undefined
A.s = 2;
print(A.s);
// CHECK-NEXT: 2
A.s = 'two';
print(A.s);
// CHECK-NEXT: two

print('private');
// CHECK-LABEL: private
print(a.getP());
// CHECK-NEXT: undefined
a.setP(3);
print(a.getP());
// CHECK-NEXT: 3
a.setP('three');
print(a.getP());
// CHECK-NEXT: three

print('static private');
// CHECK-LABEL: static private
print(A.getQ());
// CHECK-NEXT: undefined
A.setQ(4);
print(A.getQ());
// CHECK-NEXT: 4
A.setQ('four');
print(A.getQ());
// CHECK-NEXT: four

class B extends A {
  y;
}

print('inherited');
// CHECK-LABEL: inherited
const b: B = new B();
print(b.x, b.getP(), b.y);
// CHECK-NEXT: undefined undefined undefined
b.x = 5;
b.setP('five');
b.y = true;
print(b.x, b.getP(), b.y);
// CHECK-NEXT: 5 five true
b.x = 'x';
print(b.x, b.getP(), b.y);
// CHECK-NEXT: x five true

// A private field is not inherited, so this is a second #p.
class C extends A {
  #p;
  getOwnP(): any {
    return this.#p;
  }
  setOwnP(v: any): void {
    this.#p = v;
  }
}

print('two private fields');
// CHECK-LABEL: two private fields
const c: C = new C();
print(c.getP(), c.getOwnP());
// CHECK-NEXT: undefined undefined
c.setP('base');
print(c.getP(), c.getOwnP());
// CHECK-NEXT: base undefined
c.setOwnP('own');
print(c.getP(), c.getOwnP());
// CHECK-NEXT: base own

// A subclass can declare the field again, with or without an annotation. It is
// still one field.
class R {
  x;
  y: any;
  readX(): any {
    return this.x;
  }
  readY(): any {
    return this.y;
  }
}
class S extends R {
  x;
  y;
}

print('redeclared');
// CHECK-LABEL: redeclared
const s: S = new S();
print(s.x, s.readX(), s.y, s.readY());
// CHECK-NEXT: undefined undefined undefined undefined
s.x = 6;
s.y = 'six';
print(s.x, s.readX(), s.y, s.readY());
// CHECK-NEXT: 6 6 six six
const r: R = s;
r.x = 'x';
print(s.x, s.readX(), r.x);
// CHECK-NEXT: x x x

class G<T> {
  v: T;
  x;
  static s;
  #p;
  static #q;

  constructor(v: T) {
    this.v = v;
  }
  set(x: any, s: any, p: any, q: any): void {
    this.x = x;
    G.s = s;
    this.#p = p;
    G.#q = q;
  }
  show(): void {
    print(this.v, this.x, G.s, this.#p, G.#q);
  }
}

print('generic');
// CHECK-LABEL: generic
const gn: G<number> = new G<number>(7);
gn.show();
// CHECK-NEXT: 7 undefined undefined undefined undefined
gn.set(1, 's', true, null);
gn.show();
// CHECK-NEXT: 7 1 s true null
gn.set('x', 2, 'p', false);
gn.show();
// CHECK-NEXT: 7 x 2 p false
// Each specialization has its own static fields.
const gs: G<string> = new G<string>('seven');
gs.show();
// CHECK-NEXT: seven undefined undefined undefined undefined

print('class expression');
// CHECK-LABEL: class expression
const E: any = class {
  x;
  set(v: any): void {
    this.x = v;
  }
};
const e: any = new E();
print(e.x);
// CHECK-NEXT: undefined
e.set(8);
print(e.x);
// CHECK-NEXT: 8
