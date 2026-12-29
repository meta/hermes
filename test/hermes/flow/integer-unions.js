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
// RUN: %hermes -typed -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xes6-block-scoping -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// Unions with i32 and u32. In variables the integer is raw, and the tag says
// that it is a number.

'use strict';

(function () {

function str(x: any): any {
  return typeof x === 'string' ? `'${x}'` : String(x);
}
function out(name: string, ...args): void {
  print(name, args.map(str).join(' '));
}
function attempt(name: string, f: () => any): void {
  try {
    out(name, f());
  } catch (e) {
    out(name, e.name, e.message);
  }
}

// Assigned, captured, kept across a GC, in a field and an element, and passed
// through any.
function signed(x: ?i32): ?i32 {
  'noinline';
  let v: ?i32 = x;
  const get = (): ?i32 => v;
  const o: {f: ?i32} = {f: v};
  const a: Array<?i32> = [v, null, v];
  gc();
  const untyped: any = v;
  const back: ?i32 = untyped;
  out('signed', v, get(), o.f, a[1], a[2], back);
  out('  tests', typeof v, v === null, v === undefined, v == null,
      undefined != v, v === 0, v === back, v ? 'true' : 'false', !v);
  out('  select', v ?? 7, v || 8, v && 9, back ? v : 10);
  let p = v;
  p ??= 11;
  let q = v;
  q ||= 12;
  let r = v;
  r &&= 13;
  out('  assign', p, q, r, (v = 14) && v);
  attempt('  cast', () => {
    const i: i32 = x;
    return i;
  });
  return x;
}
for (const x of ([0, 1, -1, -2147483648, 2147483647, null, undefined]:
    Array<?i32>)) {
  out('  result', signed(x));
}

function unsigned(x: u32 | string): u32 | string {
  'noinline';
  let v: u32 | string = x;
  const get = (): u32 | string => v;
  const o: {f: string | u32} = {f: v};
  const a: Array<u32 | string> = [v, 'e', v];
  gc();
  const untyped: any = v;
  const back: string | u32 = untyped;
  out('unsigned', v, get(), o.f, a[1], a[2], back);
  out('  tests', typeof v, v === 'a', v === 4294967295, v === back,
      v ? 'true' : 'false', !v);
  out('  select', v || 8, v && 'b', back ? v : 'c');
  let q = v;
  q ||= 'd';
  let r = v;
  r &&= 13;
  out('  assign', q, r, (v = 'f') && v, (v = 0) || v);
  attempt('  cast', () => ((x: any): u32));
  attempt('  cast', () => ((x: any): string));
  return x;
}
for (const x of ([0, 1, 2147483648, 4294967295, '', 'a']:
    Array<string | u32>)) {
  out('  result', unsigned(x));
}

// A boolean and an object as the other type.
function withBoolean(x: u32 | boolean): void {
  'noinline';
  let v = x;
  out('boolean', v, typeof v, v === true, v === 1, v || 2, v && 3, !v);
}
for (const x of ([0, 1, 4294967295, true, false]: Array<boolean | u32>)) {
  withBoolean(x);
}
function withObject(x: i32 | {x: i32}): void {
  'noinline';
  let v = x;
  const get = (): any => v;
  gc();
  if (typeof v === 'object') out('object', get().x, ((v: any): {x: i32}).x);
  else out('object', v, get(), v || -2, v ? 1 : 0);
}
const object: {x: i32} = {x: -5};
withObject(object);
withObject(-5);
withObject(0);

// Values of different forms and types that are merged.
function merged(c: any, i: i32, u: u32, s: string, n: ?i32): void {
  'noinline';
  const x = c ? i : s;
  const y: ?u32 = c ? u : null;
  const z: i32 | string | void = c === 2 ? undefined : c ? i : s;
  let w: ?u32 = u;
  if (!c) w = null;
  out('merged', x, y, z, w, c ? i : u, n ?? u, c ? n : s, (c, i) || s);
}
merged(0, -1, 4294967295, 's', null);
merged(1, -1, 4294967295, 's', -1);
merged(2, 0, 0, 's', 0);

// Such a union can hold any number, so its values are not integers.
function withAny(x: u32 | any): any {
  'noinline';
  let v: any | u32 = x;
  const get = (): u32 | any => v;
  return get();
}
function withMixed(x: mixed | i32): mixed {
  'noinline';
  let v: i32 | mixed = x;
  return v;
}
function variables(i: i32, u: u32): void {
  'noinline';
  let a: any | u32 = u;
  let m: mixed | i32 = i;
  out('variables', a, m, withAny(u), withMixed(i));
}
out('any', withAny(1.5), withAny('a'), withMixed(1.5), withMixed(null));
variables(-1, 4294967295);

function generic<T>(x: T | u32): T | u32 {
  'noinline';
  let v: T | u32 = x;
  const get = (): u32 | T => v;
  return get();
}
function callGeneric(i: i32, u: u32, n: number, m: mixed): void {
  'noinline';
  out('generic', generic<any>(1.5), generic<any>(u), generic<mixed>(m),
      generic<number>(n), generic<number>(u), generic<i32>(i), generic<i32>(u),
      generic<u32>(u), generic<string>(u), generic<string>('t'));
}
callGeneric(-1, 4294967295, 0.5, 1.5);

// Default values, and variables that are not assigned.
function defaults(x: ?i32 = -1, y?: u32, z: u32 | string = 'z'): void {
  'noinline';
  let v: ?u32;
  let w: string | i32;
  out('defaults', x, y, z, v, typeof w, w || 'falsy');
}
defaults();
defaults(null, 4294967295, 4294967295);
(defaults: any)(0, undefined, 0);

})();

// CHECK-LABEL: signed 0 0 0 null 0 0
// CHECK-NEXT:   tests 'number' false false false true true true 'false' true
// CHECK-NEXT:   select 0 8 0 10
// CHECK-NEXT:   assign 0 12 0 14
// CHECK-NEXT:   cast 0
// CHECK-NEXT:   result 0
// CHECK-NEXT: signed 1 1 1 null 1 1
// CHECK-NEXT:   tests 'number' false false false true false true 'true' false
// CHECK-NEXT:   select 1 1 9 1
// CHECK-NEXT:   assign 1 1 13 14
// CHECK-NEXT:   cast 1
// CHECK-NEXT:   result 1
// CHECK-NEXT: signed -1 -1 -1 null -1 -1
// CHECK-NEXT:   tests 'number' false false false true false true 'true' false
// CHECK-NEXT:   select -1 -1 9 -1
// CHECK-NEXT:   assign -1 -1 13 14
// CHECK-NEXT:   cast -1
// CHECK-NEXT:   result -1
// CHECK-NEXT: signed -2147483648 -2147483648 -2147483648 null -2147483648 -2147483648
// CHECK-NEXT:   tests 'number' false false false true false true 'true' false
// CHECK-NEXT:   select -2147483648 -2147483648 9 -2147483648
// CHECK-NEXT:   assign -2147483648 -2147483648 13 14
// CHECK-NEXT:   cast -2147483648
// CHECK-NEXT:   result -2147483648
// CHECK-NEXT: signed 2147483647 2147483647 2147483647 null 2147483647 2147483647
// CHECK-NEXT:   tests 'number' false false false true false true 'true' false
// CHECK-NEXT:   select 2147483647 2147483647 9 2147483647
// CHECK-NEXT:   assign 2147483647 2147483647 13 14
// CHECK-NEXT:   cast 2147483647
// CHECK-NEXT:   result 2147483647
// CHECK-NEXT: signed null null null null null null
// CHECK-NEXT:   tests 'object' true false true false false true 'false' true
// CHECK-NEXT:   select 7 8 null 10
// CHECK-NEXT:   assign 11 12 null 14
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result null
// CHECK-NEXT: signed undefined undefined undefined null undefined undefined
// CHECK-NEXT:   tests 'undefined' false true true false false true 'false' true
// CHECK-NEXT:   select 7 8 undefined 10
// CHECK-NEXT:   assign 11 12 undefined 14
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result undefined
// CHECK-NEXT: unsigned 0 0 0 'e' 0 0
// CHECK-NEXT:   tests 'number' false false true 'false' true
// CHECK-NEXT:   select 8 0 'c'
// CHECK-NEXT:   assign 'd' 0 'f' 0
// CHECK-NEXT:   cast 0
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result 0
// CHECK-NEXT: unsigned 1 1 1 'e' 1 1
// CHECK-NEXT:   tests 'number' false false true 'true' false
// CHECK-NEXT:   select 1 'b' 1
// CHECK-NEXT:   assign 1 13 'f' 0
// CHECK-NEXT:   cast 1
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result 1
// CHECK-NEXT: unsigned 2147483648 2147483648 2147483648 'e' 2147483648 2147483648
// CHECK-NEXT:   tests 'number' false false true 'true' false
// CHECK-NEXT:   select 2147483648 'b' 2147483648
// CHECK-NEXT:   assign 2147483648 13 'f' 0
// CHECK-NEXT:   cast 2147483648
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result 2147483648
// CHECK-NEXT: unsigned 4294967295 4294967295 4294967295 'e' 4294967295 4294967295
// CHECK-NEXT:   tests 'number' false true true 'true' false
// CHECK-NEXT:   select 4294967295 'b' 4294967295
// CHECK-NEXT:   assign 4294967295 13 'f' 0
// CHECK-NEXT:   cast 4294967295
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   result 4294967295
// CHECK-NEXT: unsigned '' '' '' 'e' '' ''
// CHECK-NEXT:   tests 'string' false false true 'false' true
// CHECK-NEXT:   select 8 '' 'c'
// CHECK-NEXT:   assign 'd' '' 'f' 0
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   cast ''
// CHECK-NEXT:   result ''
// CHECK-NEXT: unsigned 'a' 'a' 'a' 'e' 'a' 'a'
// CHECK-NEXT:   tests 'string' true false true 'true' false
// CHECK-NEXT:   select 'a' 'b' 'a'
// CHECK-NEXT:   assign 'a' 13 'f' 0
// CHECK-NEXT:   cast 'TypeError' 'Checked cast failed'
// CHECK-NEXT:   cast 'a'
// CHECK-NEXT:   result 'a'
// CHECK-NEXT: boolean 0 'number' false false 2 0 true
// CHECK-NEXT: boolean 1 'number' false true 1 3 false
// CHECK-NEXT: boolean 4294967295 'number' false false 4294967295 3 false
// CHECK-NEXT: boolean true 'boolean' true false true 3 false
// CHECK-NEXT: boolean false 'boolean' false false 2 false true
// CHECK-NEXT: object -5 -5
// CHECK-NEXT: object -5 -5 -5 1
// CHECK-NEXT: object 0 0 -2 0
// CHECK-NEXT: merged 's' null 's' null 4294967295 4294967295 's' -1
// CHECK-NEXT: merged -1 4294967295 -1 4294967295 -1 -1 -1 -1
// CHECK-NEXT: merged 0 0 undefined 0 0 0 0 's'
// CHECK-NEXT: any 1.5 'a' 1.5 null
// CHECK-NEXT: variables 4294967295 -1 4294967295 -1
// CHECK-NEXT: generic 1.5 4294967295 1.5 0.5 4294967295 -1 4294967295 4294967295 4294967295 't'
// CHECK-NEXT: defaults -1 undefined 'z' undefined 'string' 'falsy'
// CHECK-NEXT: defaults null 4294967295 4294967295 undefined 'string' 'falsy'
// CHECK-NEXT: defaults 0 undefined 0 undefined 'string' 'falsy'

