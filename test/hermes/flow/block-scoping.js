/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Typed mode always has block scoping, without -Xes6-block-scoping.

'use strict';

(function () {

function show(name: string, fs: Array<() => any>): void {
  let s: string = name;
  for (const f of fs)
    s += ` ${String(f())}`;
  print(s);
}

function loops(): void {
  let fs: Array<() => any> = [];
  for (let i: number = 0; i < 3; ++i)
    fs.push((): any => i);
  show('for', fs);
// CHECK:for 0 1 2

  // The loop changes the variable of the iteration.
  fs = [];
  for (let i: number = 0; i < 6; ++i) {
    fs.push((): any => i);
    ++i;
  }
  show('for with write', fs);
// CHECK-NEXT:for with write 1 3 5

  // The closure in the initializer only sees the first value.
  fs = [];
  for (let i: number = 0, f = (): any => i; i < 3; ++i) {
    fs.push(f);
    fs.push((): any => i);
  }
  show('for with closure in the head', fs);
// CHECK-NEXT:for with closure in the head 0 0 0 1 0 2

  fs = [];
  for (let i: number = 0; i < 3; ++i) {
    const c: number = i * 10;
    fs.push((): any => c);
  }
  show('body', fs);
// CHECK-NEXT:body 0 10 20

  fs = [];
  const numbers: Array<number> = [4, 5, 6];
  for (const x of numbers)
    fs.push((): any => x);
  show('for-of', fs);
// CHECK-NEXT:for-of 4 5 6

  fs = [];
  for (const x of ('xyz': any))
    fs.push((): any => x);
  show('for-of any', fs);
// CHECK-NEXT:for-of any x y z

  fs = [];
  const object: any = {a: 1, b: 2, c: 3};
  for (const key in object)
    fs.push((): any => key);
  show('for-in', fs);
// CHECK-NEXT:for-in a b c

  fs = [];
  let n: number = 0;
  while (n < 3) {
    const c: number = n++;
    fs.push((): any => c);
  }
  show('while', fs);
// CHECK-NEXT:while 0 1 2

  fs = [];
  n = 0;
  do {
    const c: number = n++;
    fs.push((): any => c);
  } while (n < 3);
  show('do-while', fs);
// CHECK-NEXT:do-while 0 1 2

  // A var still belongs to the function.
  fs = [];
  for (var v: number = 0; v < 3; ++v)
    fs.push((): any => v);
  show('var', fs);
// CHECK-NEXT:var 3 3 3
}
loops();

// The classes of different iterations are independent.
function classes(): void {
  class Base {
    n: number;
    constructor(n: number) {
      this.n = n;
    }
  }
  const all: any[] = [];
  for (let i: number = 0; i < 3; ++i) {
    all.push(
      class Inner extends Base {
        constructor() {
          super(i);
        }
        get(): number { return this.n; }
        callGet(): number { return this.get() * 10; }
        inner(): any { return Inner; }
      },
    );
  }
  for (const C of all) {
    const o: any = new C();
    print(o.n, o.callGet(), o.inner() === C);
  }
}
classes();
// CHECK-NEXT:0 0 true
// CHECK-NEXT:1 10 true
// CHECK-NEXT:2 20 true

function* generator(): any {
  const fs: Array<() => any> = [];
  for (let i: number = 0; i < 3; ++i) {
    fs.push((): any => i);
    yield i;
  }
  show('generator', fs);
}
for (const x of (generator(): any)) {}
// CHECK-NEXT:generator 0 1 2

async function asynchronous(): any {
  const fs: Array<() => any> = [];
  for (let i: number = 0; i < 3; ++i) {
    fs.push((): any => i);
    await i;
  }
  show('async', fs);
}
asynchronous();
// CHECK-NEXT:async 0 1 2

})();
