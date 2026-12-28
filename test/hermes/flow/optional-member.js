/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -w -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -w -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -w -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -w -typed -O -exec %s | %FileCheck --match-full-lines %s

// Optional member expressions can read the members of typed objects that are
// properties. See also test/Sema/flow/optional-member-error.js.

'use strict';

class C {
  field: number = 1;
  next: ?C = null;
  method(): number {
    return 2;
  }
}
class A extends Array<C> {
  constructor() {
    super(3);
  }
  push(): number {
    return 3;
  }
}
// The name is also a method of the length of an array.
class Fixed {
  @Hermes.final toFixed(): string {
    return 'Fixed';
  }
}

(function () {
  let c: C = new C();
  c.next = new C();
  let some: ?C = c;
  let none: ?C = null;
  print(some?.field, some?.next.field, some?.next?.next?.next, none?.field);
  // CHECK-LABEL: 1 1 undefined undefined
  print((c?.method)(), typeof C?.prototype.method, C?.name);
  // CHECK-NEXT: 2 function C
  print(c?.['field'], c?.unknown);
  // CHECK-NEXT: 1 undefined

  let a: number[] = [10, 20];
  print(a?.length, a?.[1], a?.[2]);
  // CHECK-NEXT: 2 20 undefined
  let sub: A = new A();
  print(sub?.length, (sub?.push)());
  // CHECK-NEXT: 0 3
  let fixed: Fixed[] = [new Fixed()];
  const length = 'length';
  print((fixed?.[length].toFixed)(1));
  // CHECK-NEXT: 1.0
  let t: [number, C] = [30, c];
  print(t?.[0], t?.[1].field);
  // CHECK-NEXT: 30 1
  // The key is not the index 0.
  let fixedTuple: [Fixed] = [new Fixed()];
  print(fixedTuple?.[0.5]?.toFixed);
  // CHECK-NEXT: undefined
  let o: {c: ?C, length: number} = {c, length: 40};
  print(o?.c?.field, o?.length);
  // CHECK-NEXT: 1 40
  let d: {[string]: C} = {key: c};
  print(d?.key.field, d?.missing);
  // CHECK-NEXT: 1 undefined
  let s: ?string = 'abc';
  print(s?.length, (s?.charAt)(1));
  // CHECK-NEXT: 3 b
  let u: C | [number] = c;
  print(u?.field);
  // CHECK-NEXT: 1
  // The members of 'any' are not known.
  let x: any = c;
  print(x?.field, x?.unknown);
  // CHECK-NEXT: 1 undefined
})();
