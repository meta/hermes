/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SHARED %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SHARED %s
// RUN: %hermes -typed -O0 -Xes6-block-scoping %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SCOPED %s
// RUN: %hermes -typed -O -Xes6-block-scoping %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SCOPED %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SHARED %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SHARED %s
// RUN: %shermes -typed -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines --check-prefixes=CHECK,SCOPED %s

// A typed variable starts with the default value of its type, like a field. If
// its type has none, reading it before it has a value is an error.

'use strict';

(function () {
  class C {
    v: number = 5;
  }

  function test(name: string, f: () => mixed): void {
    try {
      const r: any = f();
      print(name, typeof r, String(r));
    } catch (e) {
      print(name, e.name, e.message);
    }
  }

  test('number', () => { let x: number; return x; });
// CHECK:number number 0
  test('string', () => { let x: string; return x; });
// CHECK-NEXT:string string{{ *}}
  test('boolean', () => { let x: boolean; return x; });
// CHECK-NEXT:boolean boolean false
  test('bigint', () => { let x: bigint; return x; });
// CHECK-NEXT:bigint bigint 0
  test('literal', () => { let x: 5; return x; });
// CHECK-NEXT:literal number 5
  test('nullable', () => { let x: ?C; return x; });
// CHECK-NEXT:nullable undefined undefined
  test('void', () => { let x: void; return x; });
// CHECK-NEXT:void undefined undefined
  test('null', () => { let x: null; return x; });
// CHECK-NEXT:null object null
  test('union', () => { let x: C | string; return x; });
// CHECK-NEXT:union string{{ *}}
  test('union with void', () => { let x: number | void; return x; });
// CHECK-NEXT:union with void undefined undefined
  test('any', () => { let x: any; return x; });
// CHECK-NEXT:any undefined undefined
  test('mixed', () => { let x: mixed; return x; });
// CHECK-NEXT:mixed undefined undefined
  test('no type', () => { let x; return x; });
// CHECK-NEXT:no type undefined undefined
  test('symbol', () => { let x: symbol; return typeof x; });
// CHECK-NEXT:symbol ReferenceError accessing an uninitialized variable
  test('class', () => { let x: C; return x.v; });
// CHECK-NEXT:class ReferenceError accessing an uninitialized variable
  test('array', () => { let x: Array<number>; return x.length; });
// CHECK-NEXT:array ReferenceError accessing an uninitialized variable
  test('function', () => { let x: () => number; return x(); });
// CHECK-NEXT:function ReferenceError accessing an uninitialized variable
  test('tuple', () => { let x: [number, string]; return x[0]; });
// CHECK-NEXT:tuple ReferenceError accessing an uninitialized variable
  test('object', () => { let x: {a: number}; return x.a; });
// CHECK-NEXT:object ReferenceError accessing an uninitialized variable
  test('union of objects', () => { let x: C | {a: number}; return x; });
// CHECK-NEXT:union of objects ReferenceError accessing an uninitialized variable
  test('typeof', () => { let x: number; return typeof x; });
// CHECK-NEXT:typeof string number
  test('typeof class', () => { let x: C; return typeof x; });
// CHECK-NEXT:typeof class ReferenceError accessing an uninitialized variable

  // Reads that run before the declaration.
  test('early var', () => { const r = x; var x: number = 3; return r; });
// CHECK-NEXT:early var number 0
  test('early closure', () => {
    const f = () => x;
    const r = f();
    let x: number = 3;
    return r + f();
  });
// CHECK-NEXT:early closure number 3
  test('early closure class', () => {
    const f = () => x;
    const r = f();
    const x: C = new C();
    return r;
  });
// CHECK-NEXT:early closure class ReferenceError accessing an uninitialized variable
  test('early class', () => {
    const f = () => new D().v;
    const r = f();
    class D {
      v: number = 1;
    }
    return r;
  });
// CHECK-NEXT:early class ReferenceError accessing an uninitialized variable
  test('early function', () => { return f(); function f(): number { return 4; } });
// CHECK-NEXT:early function number 4

  // Only some paths give the variable a value.
  function some(c: boolean): number {
    let x: C;
    if (c)
      x = new C();
    return x.v;
  }
  test('assigned', () => some(true));
// CHECK-NEXT:assigned number 5
  test('not assigned', () => some(false));
// CHECK-NEXT:not assigned ReferenceError accessing an uninitialized variable

  // The declaration resets the variable in each iteration.
  test('loop', () => {
    let s = '';
    for (let i: number = 0; i < 3; ++i) {
      let n: number;
      let o: C;
      s += `${n} `;
      n = i + 7;
      try {
        s += `${o.v} `;
      } catch (e) {
        s += 'error ';
      }
      o = new C();
      s += `${o.v} `;
    }
    return s;
  });
// CHECK-NEXT:loop string 0 error 5 0 error 5 0 error 5{{ *}}

  // A loop variable without a value, which the closure in the body captures.
  test('loop variable', () => {
    let f: () => number;
    let s = '';
    for (let i: number = 0, o: C, n: number; i < 2; ++i) {
      if (i === 1) {
        s += `${o.v} ${n} `;
      } else {
        s += `${n} `;
        o = new C();
        n = 9;
      }
      f = (): number => n + o.v;
    }
    return `${s}${f()}`;
  });
// CHECK-NEXT:loop variable string 0 5 9 14

  // A loop variable that never gets a value is copied between iterations.
  test('loop copy', () => {
    let s = '';
    for (let i: number = 0, o: C; i < 2; ++i) {
      const f = (): number => o.v;
      try {
        s += `${f()} `;
      } catch (e) {
        s += 'error ';
      }
    }
    return s;
  });
// CHECK-NEXT:loop copy string error error{{ *}}

  // With block scoping, the closure in the loop header only sees the variables
  // of the header, and each iteration copies them.
  test('loop header', () => {
    let s = '';
    for (let i: number = 0, n: number, o: C, f = (): number => n + o.v; i < 2;
         ++i) {
      try {
        s += `${f()} `;
      } catch (e) {
        s += 'error ';
      }
      if (i === 1)
        s += `${n} ${o.v}`;
      n = 9;
      o = new C();
    }
    return s;
  });
// SHARED-NEXT:loop header string error 14 9 5
// SCOPED-NEXT:loop header string error error 9 5

  // The default value of one loop variable reads another one, which has no value
  // yet in this iteration.
  type Row = {a: number | void, b: number, c: C};
  const rows: Array<Row> = [{a: undefined, b: 7, c: new C()}];
  test('for-of', () => {
    for (const {a = ((): number => b)(), b} of rows)
      return a;
    return 'none';
  });
// CHECK-NEXT:for-of number 0
  test('for-of class', () => {
    for (const {a = ((): number => c.v)(), c} of rows)
      return a;
    return 'none';
  });
// CHECK-NEXT:for-of class ReferenceError accessing an uninitialized variable

  // Each iteration starts with the first value again. Without block scoping,
  // the iterations share the variables.
  type Pair = {a: number | void, b: number};
  const pairs: Array<Pair> = [{a: undefined, b: 7}, {a: undefined, b: 8}];
  test('for-of twice', () => {
    let s = '';
    for (const {a = b, b} of pairs)
      s += `${a === undefined ? 'none' : a} `;
    return s;
  });
// SHARED:for-of twice string 0 7{{ *}}
// SCOPED:for-of twice string 0 0{{ *}}

  // The declaration of x resets it on one of the ways to the second read.
  function resetOnOneWay(tag: number): string {
    switch (tag) {
      case (set(), use(x.v), 1):
        let x: C;
        function set(): void {
          'noinline';
          x = new C();
        }
      default:
        use(0);
        return typeof x;
    }
  }
  function use(n: number): void {
    'noinline';
  }
  test('not reset', () => resetOnOneWay(0));
// CHECK-NEXT:not reset string object
  test('reset', () => resetOnOneWay(1));
// CHECK-NEXT:reset ReferenceError accessing an uninitialized variable

  // A function in the body has the name of a parameter.
  function hoisted(g: number = 1): number {
    function g(): number { return 2; }
    return g();
  }
  test('hoisted function', () => hoisted());
// CHECK-NEXT:hoisted function number 2

  // A parameter that is read by the default value of an earlier one.
  function early(a: number = ((): number => n)(), n: number = 2): number {
    return a + n;
  }
  test('early parameter', () => early());
// CHECK-NEXT:early parameter number 2
  function earlyClass(a: number = ((): number => c.v)(), c: C = new C()): number {
    return a + c.v;
  }
  test('early class parameter', () => earlyClass());
// CHECK-NEXT:early class parameter ReferenceError accessing an uninitialized variable

  // With parameter expressions, a var starts with the value of the parameter
  // of the same name, which is checked like an assignment.
  function copy(a: any = 1): number {
    var a: number;
    return a;
  }
  test('copied parameter', () => copy(8));
// CHECK-NEXT:copied parameter number 8
  test('wrong copied parameter', () => copy('a'));
// CHECK-NEXT:wrong copied parameter TypeError Checked cast failed
  function copyNullable(a: ?number = 3): number {
    var a: number;
    return a;
  }
  test('nullable copied parameter', () => copyNullable());
// CHECK-NEXT:nullable copied parameter number 3
  test('null copied parameter', () => copyNullable(null));
// CHECK-NEXT:null copied parameter TypeError Checked cast failed
  class Derived extends C {}
  function copyDerived(a: ?Derived = new Derived()): number {
    var a: C;
    return a.v;
  }
  test('derived copied parameter', () => copyDerived());
// CHECK-NEXT:derived copied parameter number 5
  test('null derived parameter', () => copyDerived(null));
// CHECK-NEXT:null derived parameter TypeError Checked cast failed

  // Generators keep their variables between calls.
  function* gen(): any {
    let n: number;
    let o: C;
    yield n;
    n = 3;
    o = new C();
    yield n + o.v;
  }
  test('generator', () => {
    const g: any = gen();
    return g.next().value + ' ' + g.next().value;
  });
// CHECK-NEXT:generator string 0 8
  function* genUnassigned(): any {
    let o: C;
    yield 1;
    yield o.v;
  }
  test('generator unassigned', () => {
    const g: any = genUnassigned();
    return g.next().value + g.next().value;
  });
// CHECK-NEXT:generator unassigned ReferenceError accessing an uninitialized variable

  // The declaration resets the variable, here in a call between two reads.
  function* genReset(): any {
    x = new C();
    yield (it: any): string => {
      const v = x.v;
      it.next();
      return `${v} ${typeof x}`;
    };
    let x: C;
    yield 0;
  }
  test('generator reset', () => {
    const g: any = genReset();
    return g.next().value(g);
  });
// CHECK-NEXT:generator reset ReferenceError accessing an uninitialized variable
})();
