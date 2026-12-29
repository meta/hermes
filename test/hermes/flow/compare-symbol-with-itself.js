/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s

// A relational comparison converts its operands to numbers, which throws for a
// symbol, also if both operands are the same one.

(function () {
  function name(f: () => any): string {
    try {
      return "no error: " + String(f());
    } catch (e: any) {
      return e.name;
    }
  }

  function compareSymbol(s: symbol): void {
    print(
        name((): any => { let y: any = s; return y < y; }),
        name((): any => { let y: any = s; return y <= y; }),
        name((): any => { let y: any = s; return y > y; }),
        name((): any => { let y: any = s; return y >= y; }));
  }

  // The number is an integer, so it is not NaN.
  function less(isNumber: boolean, s: symbol): any {
    "noinline";
    let x: number | symbol = isNumber ? 1 : s;
    let y: any = x;
    return y < y;
  }
  function lessOrEqual(isNumber: boolean, s: symbol): any {
    "noinline";
    let x: number | symbol = isNumber ? 1 : s;
    let y: any = x;
    return y <= y;
  }
  function greater(isNumber: boolean, s: symbol): any {
    "noinline";
    let x: number | symbol = isNumber ? 1 : s;
    let y: any = x;
    return y > y;
  }
  function greaterOrEqual(isNumber: boolean, s: symbol): any {
    "noinline";
    let x: number | symbol = isNumber ? 1 : s;
    let y: any = x;
    return y >= y;
  }

  let s: symbol = Symbol();
  compareSymbol(s);
// CHECK: TypeError TypeError TypeError TypeError
  print(
      name((): any => less(false, s)),
      name((): any => lessOrEqual(false, s)),
      name((): any => greater(false, s)),
      name((): any => greaterOrEqual(false, s)));
// CHECK-NEXT: TypeError TypeError TypeError TypeError
  print(less(true, s), lessOrEqual(true, s), greater(true, s),
        greaterOrEqual(true, s));
// CHECK-NEXT: false true false true
})();
