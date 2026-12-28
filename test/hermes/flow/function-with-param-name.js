/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// A function with the name of a parameter replaces its value. The variable has
// the type of the parameter, and the function has its own type.

'use strict';

(function () {
  function same(f: () => number): number {
    function f(): number { return 1; }
    return f();
  }
  print(same((): number => 0));
// CHECK:1

  function wider(f: (x: number) => ?number): ?number {
    function f(x: number | string): number {
      x = 'two';
      return 3;
    }
    return f(2);
  }
  print(wider((x: number): number => x));
// CHECK-NEXT:3

  function untyped(f: any): any {
    function f(x: number): number { return x + 1; }
    return f(3);
  }
  print(untyped(0));
// CHECK-NEXT:4

  function nullable(f: ?(() => number)): mixed {
    function f(): number { return 5; }
    return typeof f;
  }
  print(nullable(null));
// CHECK-NEXT:function
})();
