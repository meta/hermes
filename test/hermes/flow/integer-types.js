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

// Values of the types i32 and u32 in all kinds of places, and casts to them.
// The operators are in integer-operators.js and integer-overflow.js, and unions
// with these types in integer-unions.js.

'use strict';

(function () {

// print() shows -0 as 0.
function str(x: any): any {
  return Object.is(x, -0) ? '-0' : String(x);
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

// Casts. The bits of -1 and 4294967295 are the same.
function castsOfNumber(n: number): void {
  'noinline';
  attempt('n to i32 ' + str(n), () => (n: i32));
  attempt('n to u32 ' + str(n), () => (n as u32));
}
castsOfNumber(-2147483649);
castsOfNumber(-2147483648);
castsOfNumber(-1);
castsOfNumber(-0);
castsOfNumber(2147483647);
castsOfNumber(2147483648);
castsOfNumber(4294967295);
castsOfNumber(4294967296);
castsOfNumber(0.5);
castsOfNumber(NaN);
castsOfNumber(-Infinity);

function castsOfAny(x: any): void {
  'noinline';
  attempt('any to i32 ' + typeof x, () => (x: i32));
  attempt('any to u32 ' + typeof x, () => {
    let u: u32 = x;
    return u;
  });
}
castsOfAny(5);
castsOfAny(1.5);
castsOfAny('5');
castsOfAny(true);
castsOfAny(null);
castsOfAny(undefined);
castsOfAny(5n);
castsOfAny({valueOf: 5});

function castsOfIntegers(i: i32, u: u32): void {
  'noinline';
  attempt('i to u32', () => (i: u32));
  attempt('u to i32', () => (u: i32));
}
castsOfIntegers(-1, 2147483648);
castsOfIntegers(0, 2147483647);
castsOfIntegers(2147483647, 0);
castsOfIntegers(-2147483648, 4294967295);

// The two values have the same bits, but only one is a u32.
function castOfEither(c: boolean, i: i32, u: u32): void {
  'noinline';
  attempt('either', () => ((c ? i : u): u32));
}
castOfEither(true, -1, 4294967295);
castOfEither(false, -1, 4294967295);

// A place converts the value of a literal, so -0 is 0 in all of them.
function parameter(i: i32, u: u32 = -0): i32 {
  'noinline';
  out('parameter', i, u);
  return -0;
}
class Fields {
  static s: i32 = -0;
  static unassigned: u32;
  f: i32 = -0;
  g: u32;
  constructor(g: u32) {
    this.g = g;
  }
}
function literals(): void {
  'noinline';
  let i: i32 = -0;
  let u: u32 = 4294967295;
  const o: {x: i32, y: u32} = {x: -0, y: 4294967295};
  const a: i32[] = [-0, -2147483648];
  const t: [i32, u32] = [-0, 4294967295];
  const f: Fields = new Fields(-0);
  out('literals', i, u, o.x, o.y, a[0], a[1], t[0], t[1], f.f, f.g, Fields.s);
  out('result', parameter(-0));
  i = 5;
  i = -0;
  o.x = -0;
  a[1] = -0;
  Fields.s = -5;
  out('stores', i, o.x, a[1], Fields.s, Fields.unassigned);
  // A static field is raw, and has the sign of its own type.
  Fields.unassigned = u;
  const n: number = Fields.unassigned;
  out('static', n, Fields.unassigned, Fields.s + Fields.unassigned);
}
literals();

// A number of another type in these places becomes a number again.
function places(i: i32, u: u32, n: number, a: any, o: {n: number}): void {
  'noinline';
  n = i;
  a = u;
  o.n = u;
  const g = (x: number): any => x;
  const ns: number[] = [i, u];
  out('places', n, a, o.n, g(i), g(u), ns[0], ns[1], typeof i, typeof a);
}
places(-1, 4294967295, 0, 0, {n: 0});

// Untyped code sees numbers.
const untyped: any = {
  f(x) {
    return x + 0.5;
  },
};
function escapes(i: i32, u: u32): void {
  'noinline';
  out('escapes', untyped.f(i), untyped.f(u), `${i} ${u}`,
      JSON.stringify({i, u}));
}
escapes(-1, 4294967295);
(escapes: any)(-2, 3);

// Every way into an array.
function arrays(i: i32, a: i32[]): void {
  'noinline';
  const b: i32[] = [i, ...a, i];
  b[0] = 7;
  b[1] += i;
  b[2]++;
  [b[3]] = [i];
  let s: i32 = 0;
  for (const e of b) s += e;
  out('arrays', b[0], b[1], b[2], b[3], b.length, s);
}
arrays(-5, [10, 20]);

// A bit operation has the type of its place, if it fits.
function bitsInPlaces(i: i32, u: u32, k: number): void {
  'noinline';
  let a: i32 = i >>> 1;
  let b: u32 = i >>> 1;
  let c: u32 = i >>> 0;
  let d: u32 = i >>> k;
  let e: i32 = u & 2147483647;
  let f: u32 = u & 2147483647;
  let g: i32 = u & 2147483648;
  let h = ~u;
  let j: u32 = (0, i >>> 1);
  out('bitsInPlaces', a, b, c, d, e, f, g, h, j, (u = i >>> 1) - 1);
}
bitsInPlaces(-1, 4294967295, 32);
bitsInPlaces(-2147483648, 2147483648, 31);

// Destructuring checks the values.
function patterns(a: [i32, u32], o: any): void {
  'noinline';
  let [i, u] = a;
  let x: u32;
  attempt('patterns', () => {
    ({x} = o);
    return x;
  });
  out('patterns', i, u, x);
}
patterns([-1, 4294967295], {x: 5});
patterns([-1, 4294967295], {x: -5});

// Untyped code can store any value in an object with an indexer, and typed code
// checks what it reads.
function indexers(d: {[string]: i32}, e: {[string]: i32 | string}): void {
  'noinline';
  attempt('indexer d.x', () => d.x);
  attempt('indexer e.x', () => e['x']);
  attempt('indexer {x} = d', () => {
    const {x} = d;
    return x;
  });
  attempt('indexer {x} = e', () => {
    let {x = 'none'} = e;
    return x;
  });
}
function callIndexers(value: any): void {
  const d: {[string]: i32} = {};
  const e: {[string]: i32 | string} = {};
  (d: any).x = value;
  (e: any).x = value;
  indexers(d, e);
}
callIndexers(-5);
callIndexers(1.5);
callIndexers(true);
callIndexers(4294967295);
callIndexers('s');

// Before its first assignment, a variable is 0. A store in a function that
// comes before the declaration is checked.
const readEarly = (): any => early;
const writeEarly = (x: any): void => {
  early = x;
};
out('early', readEarly());
let early = (5: i32);
out('early', readEarly());
writeEarly(7);
attempt('early', () => writeEarly(1.5));
out('early', early);

// The variable of the body starts with 0 in every iteration, also after a
// continue, and each closure has its own i with block scoping.
function loops(n: i32): void {
  'noinline';
  let sum: i32 = 0;
  for (let i: i32 = 0; i < n; ++i) {
    let x: i32;
    sum += x;
    if (i === 1) continue;
    x = i + 1;
    sum += x;
  }
  let down: u32 = 3;
  while (down) down--;
  let odd: u32 = 0;
  for (const [a, b] of ([[1, -1], [2, -2]]: Array<[u32, i32]>)) {
    odd += a;
    sum += b;
  }
  out('loops', sum, down, odd);
}
loops(4);

// A var that has the name of a parameter starts with its value.
function varToNumber(x: i32 = -5): any {
  var x: number;
  x += 0.5;
  return x;
}
function varFromAny(x: any = 5): any {
  var x: u32;
  return x;
}
function varFromNullable(x: ?i32 = 6): any {
  var x: i32;
  return x;
}
attempt('var', () => varToNumber());
attempt('var', () => varFromAny(4294967295));
attempt('var', () => varFromAny(-1));
attempt('var', () => varFromNullable());
attempt('var', () => varFromNullable(null));

// Closures share a variable.
function counter(start: u32): () => u32 {
  let n = start;
  return () => ++n;
}
const next = counter(4294967293);
out('counter', next(), next());

// The type of a bit operation selects the overload.
class Overloads {
  @Hermes.final
  @Hermes.overload
  m(x: i32): string {
    return 'i32';
  }
  @Hermes.final
  @Hermes.overload
  m(x: u32): string {
    return 'u32';
  }
}
function overloads(o: Overloads, i: i32, u: u32): void {
  out('overloads', o.m(i), o.m(u), o.m(i >>> 1), o.m(i >>> 0), o.m(u & 1));
}
overloads(new Overloads(), 1, 2);

})();

// CHECK-LABEL: n to i32 -2147483649 TypeError Checked cast failed
// CHECK-NEXT: n to u32 -2147483649 TypeError Checked cast failed
// CHECK-NEXT: n to i32 -2147483648 -2147483648
// CHECK-NEXT: n to u32 -2147483648 TypeError Checked cast failed
// CHECK-NEXT: n to i32 -1 -1
// CHECK-NEXT: n to u32 -1 TypeError Checked cast failed
// CHECK-NEXT: n to i32 -0 0
// CHECK-NEXT: n to u32 -0 0
// CHECK-NEXT: n to i32 2147483647 2147483647
// CHECK-NEXT: n to u32 2147483647 2147483647
// CHECK-NEXT: n to i32 2147483648 TypeError Checked cast failed
// CHECK-NEXT: n to u32 2147483648 2147483648
// CHECK-NEXT: n to i32 4294967295 TypeError Checked cast failed
// CHECK-NEXT: n to u32 4294967295 4294967295
// CHECK-NEXT: n to i32 4294967296 TypeError Checked cast failed
// CHECK-NEXT: n to u32 4294967296 TypeError Checked cast failed
// CHECK-NEXT: n to i32 0.5 TypeError Checked cast failed
// CHECK-NEXT: n to u32 0.5 TypeError Checked cast failed
// CHECK-NEXT: n to i32 NaN TypeError Checked cast failed
// CHECK-NEXT: n to u32 NaN TypeError Checked cast failed
// CHECK-NEXT: n to i32 -Infinity TypeError Checked cast failed
// CHECK-NEXT: n to u32 -Infinity TypeError Checked cast failed
// CHECK-NEXT: any to i32 number 5
// CHECK-NEXT: any to u32 number 5
// CHECK-NEXT: any to i32 number TypeError Checked cast failed
// CHECK-NEXT: any to u32 number TypeError Checked cast failed
// CHECK-NEXT: any to i32 string TypeError Checked cast failed
// CHECK-NEXT: any to u32 string TypeError Checked cast failed
// CHECK-NEXT: any to i32 boolean TypeError Checked cast failed
// CHECK-NEXT: any to u32 boolean TypeError Checked cast failed
// CHECK-NEXT: any to i32 object TypeError Checked cast failed
// CHECK-NEXT: any to u32 object TypeError Checked cast failed
// CHECK-NEXT: any to i32 undefined TypeError Checked cast failed
// CHECK-NEXT: any to u32 undefined TypeError Checked cast failed
// CHECK-NEXT: any to i32 bigint TypeError Checked cast failed
// CHECK-NEXT: any to u32 bigint TypeError Checked cast failed
// CHECK-NEXT: any to i32 object TypeError Checked cast failed
// CHECK-NEXT: any to u32 object TypeError Checked cast failed
// CHECK-NEXT: i to u32 TypeError Checked cast failed
// CHECK-NEXT: u to i32 TypeError Checked cast failed
// CHECK-NEXT: i to u32 0
// CHECK-NEXT: u to i32 2147483647
// CHECK-NEXT: i to u32 2147483647
// CHECK-NEXT: u to i32 0
// CHECK-NEXT: i to u32 TypeError Checked cast failed
// CHECK-NEXT: u to i32 TypeError Checked cast failed
// CHECK-NEXT: either TypeError Checked cast failed
// CHECK-NEXT: either 4294967295
// CHECK-NEXT: literals 0 4294967295 0 4294967295 0 -2147483648 0 4294967295 0 0 0
// CHECK-NEXT: parameter 0 0
// CHECK-NEXT: result 0
// CHECK-NEXT: stores 0 0 0 -5 0
// CHECK-NEXT: static 4294967295 4294967295 4294967290
// CHECK-NEXT: places -1 4294967295 4294967295 -1 4294967295 -1 4294967295 number number
// CHECK-NEXT: escapes -0.5 4294967295.5 -1 4294967295 {"i":-1,"u":4294967295}
// CHECK-NEXT: escapes -1.5 3.5 -2 3 {"i":-2,"u":3}
// CHECK-NEXT: arrays 7 5 21 -5 4 28
// CHECK-NEXT: bitsInPlaces 2147483647 2147483647 4294967295 4294967295 2147483647 2147483647 -2147483648 0 2147483647 2147483646
// CHECK-NEXT: bitsInPlaces 1073741824 1073741824 2147483648 1 0 0 -2147483648 2147483647 1073741824 1073741823
// CHECK-NEXT: patterns 5
// CHECK-NEXT: patterns -1 4294967295 5
// CHECK-NEXT: patterns TypeError Checked cast failed
// CHECK-NEXT: patterns -1 4294967295 0
// CHECK-NEXT: indexer d.x -5
// CHECK-NEXT: indexer e.x -5
// CHECK-NEXT: indexer {x} = d -5
// CHECK-NEXT: indexer {x} = e -5
// CHECK-NEXT: indexer d.x TypeError Checked cast failed
// CHECK-NEXT: indexer e.x TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = d TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = e TypeError Checked cast failed
// CHECK-NEXT: indexer d.x TypeError Checked cast failed
// CHECK-NEXT: indexer e.x TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = d TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = e TypeError Checked cast failed
// CHECK-NEXT: indexer d.x TypeError Checked cast failed
// CHECK-NEXT: indexer e.x TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = d TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = e TypeError Checked cast failed
// CHECK-NEXT: indexer d.x TypeError Checked cast failed
// CHECK-NEXT: indexer e.x s
// CHECK-NEXT: indexer {x} = d TypeError Checked cast failed
// CHECK-NEXT: indexer {x} = e s
// CHECK-NEXT: early 0
// CHECK-NEXT: early 5
// CHECK-NEXT: early TypeError Checked cast failed
// CHECK-NEXT: early 7
// CHECK-NEXT: loops 5 0 3
// CHECK-NEXT: var -4.5
// CHECK-NEXT: var 4294967295
// CHECK-NEXT: var TypeError Checked cast failed
// CHECK-NEXT: var 6
// CHECK-NEXT: var TypeError Checked cast failed
// CHECK-NEXT: counter 4294967294 4294967295
// CHECK-NEXT: overloads i32 u32 i32 u32 u32

