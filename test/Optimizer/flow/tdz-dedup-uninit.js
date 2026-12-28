/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O4 -Xdump-functions=twice -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s

// The object is promoted to the stack, and a store in a "try" keeps its field
// there. The field starts as "uninit", which does not initialize it, so the
// check of the load must stay.

'use strict';

(function () {
  class A {
    list: number[];
    s: symbol;
  }

  function length(v: any): any {
    'noinline';
    const o: A = new A();
    try {
      if (v) {
        o.list = [1.5];
        throw 1;
      }
    } catch (e) {}
    return o.list.length;
  }

  function symbol(v: any): any {
    'noinline';
    const o: A = new A();
    try {
      if (v) {
        o.s = Symbol('a');
        throw 1;
      }
    } catch (e) {}
    return typeof o.s;
  }

  // Each iteration has a new object.
  function loop(v: any): any {
    'noinline';
    let last: any = 'none';
    for (let i = 0; i < 2; ++i) {
      const o: A = new A();
      try {
        if (i < v) {
          o.list = [1.5];
          throw 1;
        }
      } catch (e) {}
      last = o.list.length;
    }
    return last;
  }

  // The second check is redundant, and becomes a narrow.
  function twice(v: any): any {
    'noinline';
    const o: A = new A();
    try {
      if (v) {
        o.list = [1.5];
        throw 1;
      }
    } catch (e) {}
    const a = o.list;
    const b = o.list;
    return a.length + b.length;
  }

  function test(f: any, v: any): void {
    'noinline';
    try {
      print(f(v));
    } catch (e) {
      print(e.name);
    }
  }

  test(length, true);
// CHECK:1
  test(length, false);
// CHECK-NEXT:ReferenceError
  test(symbol, true);
// CHECK-NEXT:symbol
  test(symbol, false);
// CHECK-NEXT:ReferenceError
  test(loop, 2);
// CHECK-NEXT:1
  test(loop, 1);
// CHECK-NEXT:ReferenceError
  test(twice, true);
// CHECK-NEXT:2
  test(twice, false);
// CHECK-NEXT:ReferenceError
})();

// IR-LABEL:function twice({{.*}}): {{.*}}
// IR-NOT:{{.*}}AllocTypedObjectInst{{.*}}
// IR:  %{{[0-9]+}} = ThrowIfInst (:array(number)) [[LIST:%[0-9]+]]: uninit|array(number), type(uninit)
// IR-NEXT:  %{{[0-9]+}} = UnionNarrowTrustedInst (:array(number)) [[LIST]]: uninit|array(number)
// IR-NOT:{{.*}}ThrowIfInst (:array(number)){{.*}}
// IR:function_end
