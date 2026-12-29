/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -Xcheck-integer-overflow=0 -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xcheck-integer-overflow=0 -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=0 -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=0 -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xcheck-integer-overflow=1 -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Xcheck-integer-overflow=1 -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=1 -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=1 -O %s | %FileCheck --match-full-lines %s

// The results of the operators on i32 and u32 that do not overflow. They are
// the same with and without checks for overflow.

'use strict';

(function () {

// print() shows -0 as 0.
function str(x: any): any {
  return Object.is(x, -0) ? '-0' : String(x);
}
function out(name: string, ...args): void {
  print(name, args.map(str).join(' '));
}

function arithmetic(i: i32, j: i32, u: u32, v: u32): void {
  'noinline';
  out('arithmetic', i + j, i - j, -i, -j, u + v, u - v);
}
arithmetic(2147483640, 7, 4294967290, 5);
arithmetic(-2147483647, -1, 2147483648, 2147483647);
arithmetic(1, 2147483646, 1, 1);

function multiply(i: i32, j: i32, u: u32, v: u32): void {
  'noinline';
  out('multiply', i * j, u * v);
}
multiply(46340, 46341, 65535, 65537);
multiply(-2147483648, 1, 2147483648, 1);
multiply(65536, -32768, 0, 4294967295);

// The result of an operation on i32 is never -0, but -u and i % 2 are numbers.
function zeros(i: i32, j: i32, u: u32): void {
  'noinline';
  out('zeros', -i, i * j, i - i, -u, i % 2, j % 5, i / j);
}
zeros(0, -5, 0);

function mixed(i: i32, u: u32, n: number): void {
  'noinline';
  out('mixed', i + u, i - u, u * i, i + 1 + u, i + n, u - n, i / 2);
}
mixed(-1, 4294967295, 0.5);
mixed(2147483646, 4294967295, 2);

function modulo(u: u32): void {
  'noinline';
  out('modulo', u % 1, u % 10, u % 2147483648, u % 4294967295);
}
modulo(4294967295);
modulo(4294967294);
modulo(9);

function update(i: i32, u: u32, o: {x: u32}): void {
  'noinline';
  out('update', i++, i, ++i, i--, --i, u--, u, o.x++, ++o.x, o.x--, o.x);
}
update(-1, 4294967295, {x: 4294967293});

function compound(i: i32, u: u32, n: number, o: {x: i32}): void {
  'noinline';
  i += 5;
  i *= -3;
  u -= 1;
  u %= 1000;
  o.x -= i;
  n += i;
  n *= u;
  out('compound', i, u, o.x, n);
}
compound(-7, 4294967295, 0.25, {x: 2147483641});

function signed(i: i32, j: i32): void {
  'noinline';
  out('signed', i < j, i <= j, i > j, i >= j, i === j, i !== j, i < 0, 0 <= i);
}
signed(-1, 1);
signed(-2147483648, 2147483647);
signed(5, 5);

function unsigned(u: u32, v: u32): void {
  'noinline';
  out('unsigned', u < v, u <= v, u > v, u >= v, u === v, u !== v, u < 1);
}
unsigned(4294967295, 1);
unsigned(0, 2147483648);
unsigned(4294967295, 4294967295);

// These have the same bits.
function signAndSize(i: i32, u: u32): void {
  'noinline';
  out('signAndSize', i < u, i === u, i > u, i !== u, u > -1, u === 4294967295);
}
signAndSize(-1, 4294967295);
signAndSize(5, 5);

function nullable(x: ?i32, u: u32 | string): void {
  'noinline';
  out('nullable', x === null, x === undefined, x == null, x != null, x === 0,
      u === 0, u === '');
}
nullable(0, 0);
nullable(null, '');
nullable(undefined, 4294967295);

function bits(i: i32, u: u32): void {
  'noinline';
  out('bits', i | u, i & u, i ^ u, ~i, ~u, u & 255, u & 2147483647);
}
bits(-1, 4294967295);
bits(-2147483648, 2147483647);
bits(21845, 65280);

function shifts(i: i32, u: u32, count: i32): void {
  'noinline';
  out('shifts', i << count, i >> count, i >>> count, u << count, u >> count,
      u >>> count);
}
shifts(-2147483648, 4294967295, 0);
shifts(-2147483648, 4294967295, 31);
shifts(-5, 2147483648, 1);
// Only the low 5 bits of the count matter.
shifts(-5, 2147483648, 33);
shifts(1, 1, -1);

// The operands are converted like ToInt32 does.
function bitsOfNumbers(i: i32, n: number): void {
  'noinline';
  let x: i32 = n | 0;
  let y: u32 = n >>> 0;
  out('bitsOfNumbers', i | n, i ^ n, x, y);
}
bitsOfNumbers(0, 4294967297.5);
bitsOfNumbers(1, -1.9);
bitsOfNumbers(1, NaN);
bitsOfNumbers(1, 1e300);

function bitsOfAny(i: i32, a: any): void {
  'noinline';
  let x: i32 = a | 0;
  let y: u32 = a >>> 0;
  i ^= a;
  out('bitsOfAny', x, y, i);
}
bitsOfAny(3, '4294967295');
bitsOfAny(3, null);
bitsOfAny(3, {valueOf() { return -2147483648; }});
try {
  bitsOfAny(3, 5n);
} catch (e) {
  out('BigInt', e.name);
}

const ints: i32[] = [10, 20, 30];
function index(i: i32, u: u32): void {
  'noinline';
  ints[i] += 1;
  ints[u] = ints[i + 1] * 2;
  out('index', ints[i], ints[u], ints[i + 1], ints[u - 1]);
}
index(0, 2);
function badIndex(i: i32, u: u32): void {
  'noinline';
  try {
    out('load', ints[i]);
  } catch (e) {
    out('load', e.name);
  }
  try {
    ints[u] = 5;
    out('store');
  } catch (e) {
    out('store', e.name);
  }
}
badIndex(-1, 4294967295);
badIndex(-2147483648, 2147483648);
badIndex(3, 3);

})();

// CHECK-LABEL: arithmetic 2147483647 2147483633 -2147483640 -7 4294967295 4294967285
// CHECK-NEXT: arithmetic -2147483648 -2147483646 2147483647 1 4294967295 1
// CHECK-NEXT: arithmetic 2147483647 -2147483645 -1 -2147483646 2 0
// CHECK-NEXT: multiply 2147441940 4294967295
// CHECK-NEXT: multiply -2147483648 2147483648
// CHECK-NEXT: multiply -2147483648 0
// CHECK-NEXT: zeros 0 0 0 -0 0 -0 -0
// CHECK-NEXT: mixed 4294967294 -4294967296 -4294967295 4294967295 -0.5 4294967294.5 -0.5
// CHECK-NEXT: mixed 6442450941 -2147483649 9223372026117358000 6442450942 2147483648 4294967293 1073741823
// CHECK-NEXT: modulo 0 5 2147483647 0
// CHECK-NEXT: modulo 0 4 2147483646 4294967294
// CHECK-NEXT: modulo 0 9 9 9
// CHECK-NEXT: update -1 0 1 1 -1 4294967295 4294967294 4294967293 4294967295 4294967295 4294967294
// CHECK-NEXT: compound 6 294 2147483635 1837.5
// CHECK-NEXT: signed true true false false false true true false
// CHECK-NEXT: signed true true false false false true true false
// CHECK-NEXT: signed false true false true true false false true
// CHECK-NEXT: unsigned false false true true false true false
// CHECK-NEXT: unsigned true true false false false true true
// CHECK-NEXT: unsigned false true false true true false false
// CHECK-NEXT: signAndSize true false false true true true
// CHECK-NEXT: signAndSize false true false false true false
// CHECK-NEXT: nullable false false false true true true false
// CHECK-NEXT: nullable true false true false false false true
// CHECK-NEXT: nullable false true true false false false false
// CHECK-NEXT: bits -1 -1 0 0 0 255 2147483647
// CHECK-NEXT: bits -1 0 -1 2147483647 -2147483648 255 2147483647
// CHECK-NEXT: bits 65365 21760 43605 -21846 -65281 0 65280
// CHECK-NEXT: shifts -2147483648 -2147483648 2147483648 -1 -1 4294967295
// CHECK-NEXT: shifts 0 -1 1 -2147483648 -1 1
// CHECK-NEXT: shifts -10 -3 2147483645 0 -1073741824 1073741824
// CHECK-NEXT: shifts -10 -3 2147483645 0 -1073741824 1073741824
// CHECK-NEXT: shifts -2147483648 0 0 -2147483648 0 0
// CHECK-NEXT: bitsOfNumbers 1 1 1 1
// CHECK-NEXT: bitsOfNumbers -1 -2 -1 4294967295
// CHECK-NEXT: bitsOfNumbers 1 1 0 0
// CHECK-NEXT: bitsOfNumbers 1 1 0 0
// CHECK-NEXT: bitsOfAny -1 4294967295 -4
// CHECK-NEXT: bitsOfAny 0 0 3
// CHECK-NEXT: bitsOfAny -2147483648 2147483648 -2147483645
// CHECK-NEXT: BigInt TypeError
// CHECK-NEXT: index 11 40 20 20
// CHECK-NEXT: load RangeError
// CHECK-NEXT: store RangeError
// CHECK-NEXT: load RangeError
// CHECK-NEXT: store RangeError
// CHECK-NEXT: load RangeError
// CHECK-NEXT: store RangeError

