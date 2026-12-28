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

// Member calls with explicit type arguments on receivers that need a cast, and
// on members of type any.

'use strict';

class C {
  fn: any = (x: any): any => x;
  @Hermes.final generic<T>(x: T): T {
    return x;
  }
  @Hermes.final pair<T, U>(x: T, y: U): [T, U] {
    return [x, y];
  }
  @Hermes.final call<T>(x: T): T {
    return x;
  }
  @Hermes.final @Hermes.overload over(x: number): string {
    return 'number';
  }
  @Hermes.final @Hermes.overload over<T>(x: T): string {
    return 'generic';
  }
  @Hermes.final #secret<T>(x: T): T {
    return x;
  }
  @Hermes.final static secret(c: ?C): number {
    return c.#secret<number>(7);
  }
}

(function () {
  let c: ?C = new C();
  print(c.generic<number>(1), c.generic<string>('a'));
  // CHECK-LABEL: 1 a
  // The second type argument is inferred.
  print(c.pair<number>(2, 'b')[1]);
  // CHECK-NEXT: b
  print(c.call<number>(3), c.over<number>(4), C.secret(c));
  // CHECK-NEXT: 3 generic 7
  let o: {c: ?C} = {c};
  print(o.c.generic<number>(5));
  // CHECK-NEXT: 5
  let a: ?(number[]) = [1, 2];
  print(a.map<string>((x: number): string => 'm' + String(x))[1]);
  // CHECK-NEXT: m2

  let none: ?C = null;
  try {
    none.generic<number>(1);
  } catch (e) {
    print(e.name);
  }
  // CHECK-NEXT: TypeError

  // Type arguments are ignored for any.
  let x: any = c;
  let p: {fn: any} = {fn: (x: any): any => x};
  print(x.fn<number>(1), p.fn<number>(2), c.fn<number>(3));
  // CHECK-NEXT: 1 2 3
})();
