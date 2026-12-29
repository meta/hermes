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

// A cast from `any` to the type of a number literal does not check the value,
// so a variable of such a type can hold any number. An operation on integers
// must still not have a wrong result: it uses the value or throws an error.

'use strict';

(function () {

const input: any = (x: any): any => x;

function test(name: string, f: () => any): void {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name, e.message);
  }
}

// The result has an integer type, so the operand must be one.
test('+', () => {
  const one: 1 = input(1.5);
  const i: i32 = 1;
  return i + one;
});
// CHECK: + TypeError Checked cast failed
test('- *', () => {
  const one: 1 = input(-2);
  const i: i32 = 7;
  return i - one * i;
});
// CHECK-NEXT: - * 21
test('u32 +', () => {
  const one: 1 = input(-1);
  const u: u32 = 7;
  return u + one;
});
// CHECK-NEXT: u32 + TypeError Checked cast failed
test('+ i32', () => {
  const one: 1 = input(1.5);
  const i: i32 = 1;
  return one + i;
});
// CHECK-NEXT: + i32 TypeError Checked cast failed
test('+=', () => {
  const one: 1 = input(1.5);
  let i: i32 = 1;
  i += one;
  return i;
});
// CHECK-NEXT: += TypeError Checked cast failed
test('?:', () => {
  const one: 1 = input(1.5);
  const no: boolean = input(false);
  const i: i32 = 3;
  return no ? i : one;
});
// CHECK-NEXT: ?: TypeError Checked cast failed
test('??', () => {
  const one: 1 = input(1.5);
  const n: ?i32 = null;
  return n ?? one;
});
// CHECK-NEXT: ?? TypeError Checked cast failed
test('??=', () => {
  const one: 1 = input(1.5);
  let n: ?i32 = null;
  return n ??= one;
});
// CHECK-NEXT: ??= TypeError Checked cast failed
test('??= left', () => {
  let one: ?1 = input(1.5);
  const i: i32 = (one ??= 1);
  return i;
});
// CHECK-NEXT: ??= left TypeError Checked cast failed

// The remainder has an integer type if the divisor is such a literal.
test('%', () => {
  const seven: 7 = input(6);
  const u: u32 = 13;
  return u % seven;
});
// CHECK-NEXT: % 1
test('% 0', () => {
  const seven: 7 = input(0);
  const u: u32 = 13;
  return u % seven;
});
// CHECK-NEXT: % 0 TypeError Checked cast failed
test('% 2.5', () => {
  const seven: 7 = input(2.5);
  const u: u32 = 13;
  return u % seven;
});
// CHECK-NEXT: % 2.5 TypeError Checked cast failed
test('%=', () => {
  const seven: 7 = input(-5);
  let u: u32 = 13;
  u %= seven;
  return u;
});
// CHECK-NEXT: %= 3
test('% cast', () => { const u: u32 = 13; return u % ((2.5: any): 7); });
// CHECK-NEXT: % cast TypeError Checked cast failed
test('% cast 0', () => { const u: u32 = 13; return u % ((0: any): 7); });
// CHECK-NEXT: % cast 0 TypeError Checked cast failed

// A mask or a count can decide that the result has the other integer type.
test('& i32', () => {
  const mask: 255 = input(-1);
  const i: i32 = -1;
  return i & mask;
});
// CHECK-NEXT: & i32 -1
test('& u32', () => {
  const mask: 255 = input(-1);
  const i: i32 = -1;
  const u: u32 = i & mask;
  return u;
});
// CHECK-NEXT: & u32 TypeError Checked cast failed
test('& left', () => {
  const mask: 255 = input(-1);
  const u: u32 = mask & -1;
  return u;
});
// CHECK-NEXT: & left TypeError Checked cast failed
test('& any', () => {
  const mask: 255 = input(-1);
  const x: any = -1;
  const u: u32 = x & mask;
  return u;
});
// CHECK-NEXT: & any TypeError Checked cast failed
test('>>>', () => {
  const count: 1 = input(32);
  const i: i32 = -1;
  const shifted: i32 = i >>> count;
  return shifted;
});
// CHECK-NEXT: >>> TypeError Checked cast failed
test('>>> 1', () => {
  const count: 1 = input(33);
  const i: i32 = -1;
  const shifted: i32 = i >>> count;
  return shifted;
});
// CHECK-NEXT: >>> 1 2147483647

// Other operands of bit operations and comparisons can be any number.
test('| *', () => {
  const one: 1 = input(1.5);
  const i: i32 = 3;
  return (i * one) | 0;
});
// CHECK-NEXT: | * 4
test('| +', () => {
  const one: 1 = input(1e300);
  const i: i32 = 3;
  return (i + one) | 0;
});
// CHECK-NEXT: | + 0
test('| ?:', () => {
  const two: 2 = input(0.5);
  const yes: boolean = input(true);
  const i: i32 = 3;
  return (i * (yes ? two : 1)) | 0;
});
// CHECK-NEXT: | ?: 1
test('| ?: other', () => {
  const two: 2 = input(0.5);
  const no: boolean = input(false);
  const i: i32 = 3;
  return (i * (no ? 1 : two)) | 0;
});
// CHECK-NEXT: | ?: other 1
test('| comma', () => {
  const two: 2 = input(0.5);
  const i: i32 = 3;
  return (i * (1, two)) | 0;
});
// CHECK-NEXT: | comma 1
test('<<', () => {
  const one: 1 = input(4294967297.5);
  const i: i32 = 3;
  return i << one;
});
// CHECK-NEXT: << 6
test('<', () => {
  const one: 1 = input(1.5);
  const i: i32 = 1;
  return i < one;
});
// CHECK-NEXT: < true
test('===', () => {
  const one: 1 = input(1.5);
  const i: i32 = 1;
  return i === one;
});
// CHECK-NEXT: === false
test('>= ?:', () => {
  const one: 1 = input(4294967296);
  const yes: boolean = input(true);
  const u: u32 = 0;
  return u >= (yes ? one : 2);
});
// CHECK-NEXT: >= ?: false

// Places with an integer type.
test('variable', () => {
  const one: 1 = input(1.5);
  const i: i32 = one;
  return i;
});
// CHECK-NEXT: variable TypeError Checked cast failed
test('nullable', () => {
  const one: ?1 = input(null);
  const i: ?i32 = one;
  return i;
});
// CHECK-NEXT: nullable null
test('nullable number', () => {
  const one: ?1 = input(-3);
  const i: ?i32 = one;
  return i;
});
// CHECK-NEXT: nullable number -3
test('nullable other', () => {
  const one: ?1 = input(1.5);
  const i: ?i32 = one;
  return i;
});
// CHECK-NEXT: nullable other TypeError Checked cast failed
test('late', () => {
  const one: 1 = input(1.5);
  const set = () => { y = one; };
  let y = (3: i32);
  set();
  return y;
});
// CHECK-NEXT: late TypeError Checked cast failed
test('argument', () => {
  const one: 1 = input(1.5);
  const f = (i: i32): i32 => i;
  return f(one);
});
// CHECK-NEXT: argument TypeError Checked cast failed
test('default', () => {
  const one: 1 = input(1.5);
  const f = (i: i32 = one): i32 => i;
  return f();
});
// CHECK-NEXT: default TypeError Checked cast failed
test('result', () => {
  const one: 1 = input(1.5);
  const f = (): i32 => one;
  return f();
});
// CHECK-NEXT: result TypeError Checked cast failed
test('field', () => {
  const one: 1 = input(1.5);
  const o: {x: i32} = {x: one};
  return o.x;
});
// CHECK-NEXT: field TypeError Checked cast failed
test('element', () => {
  const one: 1 = input(1.5);
  const a: i32[] = [one];
  return a[0];
});
// CHECK-NEXT: element TypeError Checked cast failed
test('-0', () => {
  const zero: 0 = input(-0);
  const i: i32 = zero;
  return 1 / i;
});
// CHECK-NEXT: -0 Infinity

})();
