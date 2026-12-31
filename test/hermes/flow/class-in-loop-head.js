/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -Xes6-block-scoping -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xes6-block-scoping -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xes6-block-scoping -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xes6-block-scoping -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// With block scoping, the head of a loop and each iteration have their own
// variables. A typed class that is created in the head must work in the body.

'use strict';

(function () {

class Base {
  n: number;
  constructor(n: number) {
    this.n = n;
  }
  get(): number { return this.n; }
}

print('for');
// CHECK-LABEL: for
{
  // The closures of the head see the first value of the variable.
  for (
    let i: number = 0,
      C = class {
        x: number = 5;
        first(): number { return i; }
        sum(): number { return this.first() + this.x; }
      };
    i < 2;
    i++
  ) {
    const o = new C();
    const f = (): number => new C().sum() + i;
    print(i, o.x, o.first(), o.sum(), f());
  }
// CHECK-NEXT: 0 5 0 5 5
// CHECK-NEXT: 1 5 0 5 6
}

print('superclass');
// CHECK-LABEL: superclass
{
  for (
    let i: number = 0,
      C = class Inner extends Base {
        y: number = 10;
        constructor(n: number) {
          super(n + 1);
        }
        get(): number { return super.get() + this.y; }
        inner(): any { return Inner; }
      };
    i < 2;
    i++
  ) {
    const b: Base = new C(i);
    class D extends C {
      constructor() {
        super(100);
      }
      get(): number { return super.get() * 2; }
    }
    const E: any = class extends C {};
    print(b.get(), new D().get(), new E(7).get(), new C(0).inner() === C);
  }
// CHECK-NEXT: 11 222 18 true
// CHECK-NEXT: 12 222 18 true
}

print('for-of');
// CHECK-LABEL: for-of
{
  for (const C of [
    class extends Base {
      x: number = 5;
      get(): number { return super.get() + this.x; }
    },
  ]) {
    const b: Base = new C(1);
    const f = (): number => new C(2).get();
    class D extends C {}
    print(b.get(), f(), new D(3).get());
  }
// CHECK-NEXT: 6 7 8
}

print('generic function');
// CHECK-LABEL: generic function
{
  // The class is in the scope around the loop.
  function make<T>(C: T, result: any): any {
    print(new C().x);
    return result;
  }
  for (const k in make(class { x: number = 1; }, JSON.parse('{"p": 1}'))) {
    const f = (): any => k;
    print(f());
  }
  for (const c of (make(class { x: number = 2; }, 'q'): any)) {
    const f = (): any => c;
    print(f());
  }
  for (const n of [make(class { x: number = 3; }, 'r')]) {
    const f = (): any => n;
    print(f());
  }
  for (let i: any = make(class { x: number = 4; }, 's'); i; i = null) {
    const f = (): any => i;
    print(f());
  }
// CHECK-NEXT: 1
// CHECK-NEXT: p
// CHECK-NEXT: 2
// CHECK-NEXT: q
// CHECK-NEXT: 3
// CHECK-NEXT: r
// CHECK-NEXT: 4
// CHECK-NEXT: s
}

print('nested');
// CHECK-LABEL: nested
{
  for (let i: number = 0, A = class { a: number = 1; }; i < 2; i++) {
    for (let j: number = i, B = class extends A { b: number = 2; }; j < 2; j++) {
      const o = new B();
      print(i, j, new A().a, o.a, o.b);
    }
  }
// CHECK-NEXT: 0 0 1 1 2
// CHECK-NEXT: 0 1 1 1 2
// CHECK-NEXT: 1 1 1 1 2
}

print('finally');
// CHECK-LABEL: finally
{
  // The finally block is compiled more than once.
  function f(early: boolean): void {
    try {
      if (early)
        return;
    } finally {
      for (let i: number = 0, C = class { x: number = 3; }; i < 2; i++) {
        const D: any = class extends C { y: number = i; };
        print(early, new C().x, new D().y);
      }
    }
  }
  f(true);
  f(false);
// CHECK-NEXT: true 3 0
// CHECK-NEXT: true 3 1
// CHECK-NEXT: false 3 0
// CHECK-NEXT: false 3 1
}

print('conditional');
// CHECK-LABEL: conditional
{
  // The class is not always created.
  function f(cond: boolean): void {
    'noinline';
    const fs: Array<() => number> = [];
    for (
      let i: number = 0,
        C: any = cond ? class { x: number = 4; } : null,
        g: any = cond ? function self(): any { return self; } : null;
      i < 2;
      i++
    ) {
      fs.push((): number => i);
      print(i, C ? new C().x : 'none', g ? g() === g : 'none');
    }
    print(fs[0](), fs[1]());
  }
  f(false);
  f(true);
// CHECK-NEXT: 0 none none
// CHECK-NEXT: 1 none none
// CHECK-NEXT: 0 1
// CHECK-NEXT: 0 4 true
// CHECK-NEXT: 1 4 true
// CHECK-NEXT: 0 1
}

print('closures');
// CHECK-LABEL: closures
{
  // Each run of the inner loop has its own class.
  const fs: Array<() => any> = [];
  for (let i: number = 0; i < 2; i++) {
    for (let j: number = 0, C = class { x: number = i; }; j < 1; j++)
      fs.push((): any => new C().x);
    for (const C of [class { x: number = i + 10; }])
      fs.push((): any => new C().x);
  }
  for (const f of fs)
    print(f());
// CHECK-NEXT: 0
// CHECK-NEXT: 10
// CHECK-NEXT: 1
// CHECK-NEXT: 11
}

print('generator');
// CHECK-LABEL: generator
{
  function* g(): any {
    for (
      let i: number = 0,
        C = class extends Base {
          get(): number { return super.get() + i; }
        };
      i < 2;
      i++
    ) {
      yield i;
      const b: Base = new C(i + 20);
      yield b.get();
    }
    for (const C of [class { x: number = 6; }]) {
      yield 'for-of';
      yield new C().x;
    }
  }
  for (const v of (g(): any))
    print(v);
// CHECK-NEXT: 0
// CHECK-NEXT: 20
// CHECK-NEXT: 1
// CHECK-NEXT: 21
// CHECK-NEXT: for-of
// CHECK-NEXT: 6
}

})();
