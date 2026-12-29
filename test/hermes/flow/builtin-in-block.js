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

// A builtin is found by the calls in the scope of its declaration. If there is
// more than one, it is the innermost.

'use strict';

(function () {
  function block(enabled: boolean): void {
    if (enabled) {
      function probe(this: number): number {
        'builtin';
        return 7;
      }
      print((1).probe());
      const nested = (): number => (2).probe();
      print(nested());
    }
  }
  block(true);
// CHECK:7
// CHECK-NEXT:7
  block(false);

  // Two functions with their own builtin of the same name.
  function first(): number {
    function probe(this: number): number {
      'builtin';
      return 1;
    }
    return (1).probe();
  }
  function second(): number {
    function probe(this: number): number {
      'builtin';
      return 2;
    }
    return (1).probe();
  }
  print(first(), second());
// CHECK-NEXT:1 2

  function outer(): void {
    function probe(this: number): string {
      'builtin';
      return 'outer';
    }
    print((1).probe());
    {
      function probe(this: number): string {
        'builtin';
        return 'inner';
      }
      print((1).probe());
    }
    print((1).probe());
  }
  outer();
// CHECK-NEXT:outer
// CHECK-NEXT:inner
// CHECK-NEXT:outer

  // It can have the name of one in the typed library, which itself still calls
  // its own.
  function library(): void {
    function charAt(this: string, pos: number): string {
      'builtin';
      return 'mine';
    }
    print('abc'.charAt(1));
  }
  library();
// CHECK-NEXT:mine
  print('abc'.charAt(1));
// CHECK-NEXT:b

  // The type of the receiver and the name select it.
  function receivers(): void {
    function probe(this: number): string {
      'builtin';
      return 'number';
    }
    function probe(this: string): string {
      'builtin';
      return 'string';
    }
    print((1).probe(), 'a'.probe());
    {
      // A type does not hide it.
      type Stringprobe = boolean;
      const typed: Stringprobe = true;
      print('a'.probe(), typed);
    }
  }
  receivers();
// CHECK-NEXT:number string
// CHECK-NEXT:string true

  // The last one in a scope counts.
  function last(): void {
    function probe(this: number): string {
      'builtin';
      return 'first';
    }
    function probe(this: number): string {
      'builtin';
      return 'last';
    }
    print((1).probe());
  }
  last();
// CHECK-NEXT:last

  // In a generic function.
  function generic<T>(x: T): T {
    function probe(this: number, y: T): T {
      'builtin';
      return y;
    }
    return (1).probe(x);
  }
  print(generic<number>(5), generic<string>('s'));
// CHECK-NEXT:5 s
})();
