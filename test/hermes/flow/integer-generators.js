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

// Variables of type i32 and u32, and of unions with them, that a generator
// keeps across a yield. They are raw there, and what it yields and gets is a
// number.

'use strict';

(function () {

function out(...args): void {
  print(args.map(String).join(' '));
}
function run(name: string, iterable: any): void {
  try {
    for (const value of iterable) out(name, value);
  } catch (e) {
    out(name, e.name, e.message);
  }
}

// A negative value, a large one, and both after a GC.
function *keep(i: i32, u: u32): any {
  let v: i32 = i - 1;
  let w = u - 1;
  yield v;
  gc();
  yield w;
  v += 2;
  w += 1;
  yield v;
  yield w;
  yield i < 0 && u > 2147483648;
}
run('keep', keep(-5, 4294967295));

function *loop(n: i32): any {
  for (let i: i32 = -1; i < n; ++i) yield i;
  for (let u: u32 = 3; u; --u) yield u;
}
run('loop', loop(2));

// The value of a union in a temporary, while the other operand yields.
function *temporaries(i: i32, u: u32, n: ?i32): any {
  out('sum', i + (((yield 'a'): any): i32));
  out('compare', u > (((yield 'b'): any): u32));
  out('select', n ?? (((yield 'c'): any): i32));
}
function resume(g: any, ...values): void {
  g.next();
  for (const value of values) {
    try {
      g.next(value);
    } catch (e) {
      out(e.name, e.message);
    }
  }
}
resume(temporaries(-1, 4294967295, null), -4, 4294967294, -7);
resume(temporaries(-1, 0, 3), -2147483647, 0);
resume(temporaries(-1, 0, 3), 1.5);

function *unions(x: ?u32, y: i32 | string): any {
  let v = x;
  const get = (): any => v;
  yield get();
  gc();
  v ??= 4294967295;
  yield v;
  yield y;
  y = -2147483648;
  yield y;
  let unassigned: ?i32;
  yield unassigned;
  return y;
}
run('unions', unions(null, 's'));
run('unions', unions(2147483648, -1));

// Parameters with a default value, which is chosen at the first call of next().
function *defaults(i: i32 = -1, u: ?u32 = 4294967295): any {
  yield i;
  yield u;
}
run('defaults', (defaults: any)());
run('defaults', (defaults: any)(undefined, null));

// A store before a throw in a try is seen after it, also after a yield.
function *throws(i: i32, a: any): any {
  let v: i32 = 0;
  let w: ?u32;
  try {
    v = i;
    yield v;
    w = 4294967295;
    v = (a: i32);
    yield 'no';
  } catch (e) {
    yield v;
    yield w;
    v--;
  } finally {
    yield v;
  }
}
run('throws', throws(-8, 1.5));

})();

// CHECK-LABEL: keep -6
// CHECK-NEXT: keep 4294967294
// CHECK-NEXT: keep -4
// CHECK-NEXT: keep 4294967295
// CHECK-NEXT: keep true
// CHECK-NEXT: loop -1
// CHECK-NEXT: loop 0
// CHECK-NEXT: loop 1
// CHECK-NEXT: loop 3
// CHECK-NEXT: loop 2
// CHECK-NEXT: loop 1
// CHECK-NEXT: sum -5
// CHECK-NEXT: compare true
// CHECK-NEXT: select -7
// CHECK-NEXT: sum -2147483648
// CHECK-NEXT: compare false
// CHECK-NEXT: select 3
// CHECK-NEXT: TypeError Checked cast failed
// CHECK-NEXT: unions null
// CHECK-NEXT: unions 4294967295
// CHECK-NEXT: unions s
// CHECK-NEXT: unions -2147483648
// CHECK-NEXT: unions undefined
// CHECK-NEXT: unions 2147483648
// CHECK-NEXT: unions 2147483648
// CHECK-NEXT: unions -1
// CHECK-NEXT: unions -2147483648
// CHECK-NEXT: unions undefined
// CHECK-NEXT: defaults -1
// CHECK-NEXT: defaults 4294967295
// CHECK-NEXT: defaults -1
// CHECK-NEXT: defaults null
// CHECK-NEXT: throws -8
// CHECK-NEXT: throws -8
// CHECK-NEXT: throws 4294967295
// CHECK-NEXT: throws -9

