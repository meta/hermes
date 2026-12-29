/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck --match-full-lines %s

'use strict';

// An expression whose value always fits an integer type can be used as one, in
// each kind of place that expects a type: literals, and bit operations on
// numbers without an integer type, or on a number and an any. Everything here
// compiles without an explicit cast.

function fits(n: number, m: number, a: any): void {
  // An unsigned shift is a u32, and with a literal from 1 to 31 also an i32.
  let u1: u32 = n >>> 0;
  let u2: u32 = n >>> 1;
  let u3: u32 = n >>> m;
  let u4: u32 = a >>> n;
  let i1: i32 = n >>> 1;
  let i2: i32 = (n + m) >>> 31;
  let i3: i32 = a >>> 1;
  // The & with a literal from 0 to 2^31 - 1 fits both.
  let u5: u32 = n & 255;
  let u6: u32 = 0 & n;
  let u7: u32 = a & 2147483647;
  let i4: i32 = n & 255;
  // All others are an i32.
  let i5: i32 = n | 0;
  let i6: i32 = n & m;
  let i7: i32 = n ^ a;
  let i8: i32 = a << n;
  let i9: i32 = n >> 1;
  let i10: i32 = ~n;
  let i11: i32 = n & -1;
}

// If the expression fits the expected type, it gets that instead of the type of
// its operands.
function chosen(i: i32, u: u32): void {
  let u1: u32 = i >>> 1;
  let u2: u32 = i & 255;
  let i1: i32 = u >>> 1;
  let i2: i32 = u & 255;
  let u3: ?u32 = i >>> 1;
  let s: string | i32 = u >>> 1;
}

// The type is passed down to the values that an expression selects.
function selected(c: boolean, n: number, o: ?u32): void {
  let x1: i32 = c ? n >>> 1 : n | 0;
  let x2: u32 = c ? 5 : (c ? n >>> 0 : n & 1);
  let x3: u32 = o ?? n >>> 0;
  let x4: u32 = o || (n >>> 1);
  let x5: i32 = c ? 1 : (n, n | 0);
  let x6: ?i32 = (n, (c, n >>> 1));
  let x7: boolean | i32 = c && n | 0;
}

function places(n: number, p: u32 = n >>> 0, {q = n | 0}: {q: i32}): i32 {
  let i: i32 = 0;
  let o: {x: i32, y: ?u32} = {x: n | 0, y: n >>> 0};
  let t: [i32, u32] = [n >>> 1, n >>> 1];
  let array: i32[] = [n | 0, n >>> 1, ...[n | 0]];
  let k: {[string]: u32} = {['a']: n >>> 0, [(n, 'b')]: n & 1};
  i = n | 0;
  o.x = i = n >>> 1;
  o.y ??= n >>> 0;
  array[0] = ~n;
  ({x: i = n | 0} = o);
  places(1, n >>> 0, {q: n | 0});
  const arrow: (x: i32) => u32 = (x) => n >>> 0;
  arrow(n | 0);
  ((x: i32, ...r: u32[]): void => {})(n | 0, n >>> 0);
  let cast = ((n | 0: i32), (n >>> 0: u32));
  return n | 0;
}
class C {
  x: i32 = 1.5 | 0;
  static y: u32 = -1 >>> 0;
  constructor(x: i32, n: number) {
    this.x = n | 0;
  }
  @Hermes.final
  set z(value: u32) {}
}
new C(1.5 | 0, 1).z = 1.5 >>> 0;

// Compound assignments expect the type of the target.
function compound(i: i32, u: u32, n: number, a: any, o: {x: i32}): void {
  i += 1;
  i -= i;
  i *= 31;
  i |= n;
  i ^= u;
  i &= a;
  i <<= u;
  i >>= n;
  i >>>= 1;
  i += a;
  u += 4294967295;
  u -= u;
  u *= u;
  u %= 7;
  u &= 255;
  u >>>= 1;
  u >>>= 0;
  u >>>= n;
  o.x += i;
  o.x |= n;
  n += i;
  n |= u;
  n /= u;
}
function compoundUnions(c: boolean, i: i32, u: u32, n: number): void {
  i += c ? 1 : 0;
  i -= c ? 1 : -1;
  u += c ? 1 : 0;
  u &= c ? 1 : 255;
  i >>>= c ? 1 : 2;
  i = n >>> (c ? 1 : 31);
  u = n & (c ? 0 : 2147483647);
  i = (i + (c ? 1 : 0)) * 5;
}

// An untyped target takes any value, and the operations on it are the ones of
// number.
let anyValue: any = 1;
let anyResult1 = (anyValue |= ((1: any): i32));
// CHECK: Decl %d.{{[0-9]+}} 'anyResult1' Let : number

// Literals in a type, and in a nullable one.
function literalTypes(five: 5, oneOrTwo: 1 | 2, nullable: ?(1 | 2)): void {
  let u1: u32 = five;
  let u2: u32 = oneOrTwo;
  let u3: u32 = nullable;
  let s: u32 | string = nullable;
  let k: {[i32]: string} = {[five]: 'a', [oneOrTwo]: 'b', [-1]: 'c'};
}

// Where no type is expected, the operands decide.
class Overloaded {
  @Hermes.final @Hermes.overload
  m(x: i32): i32 { return x; }
  @Hermes.final @Hermes.overload
  m(x: u32): u32 { return x; }
}
let shifted = new Overloaded().m(((1: any): i32) >>> 1);
// CHECK: Decl %d.{{[0-9]+}} 'shifted' Let : i32
function generic<T>(x: T): T { return x; }
let instance = generic(((1: any): u32) & 1);
// CHECK: Decl %d.{{[0-9]+}} 'instance' Let : u32

// The result of an assignment is the converted literal, also if the type of the
// target has other parts, as for number.
function assignmentResults(s: string | i32, o: ?u32, i: i32): void {
  let r1 = (s = 5);
// CHECK: Decl %d.{{[0-9]+}} 'r1' Let : i32
  let r2 = (o ??= 7);
// CHECK: Decl %d.{{[0-9]+}} 'r2' Let : u32
  let r3 = (o ||= 7);
// CHECK: Decl %d.{{[0-9]+}} 'r3' Let : u32
  let r4 = (i &&= 7);
// CHECK: Decl %d.{{[0-9]+}} 'r4' Let : i32
  i = s = 5;
}

// The key of an indexer with an integer type.
function keys(
  n: number,
  a: any,
  i32Keys: {[i32]: string},
  nullable: ?{[u32]: string},
  stringOrI32Keys: {[string | i32]: string},
): void {
  let k1: {[i32]: string} = {[n | 0]: 'a', [a >>> 1]: 'b'};
  let k2: {[u32]: string} = {[n >>> 0]: 'a'};
  i32Keys[n | 0];
  i32Keys[n >>> 1] = 'a';
  i32Keys[n | 0] += 'a';
  [i32Keys[n | 0]] = ['a'];
  i32Keys[(n, n | 0)];
  nullable[n >>> 0];
  stringOrI32Keys[n | 0];
}

// The other operands of a comma do not get its type.
function comma(n: number, i: i32): void {
  i = (n | 0, n | 0);
}
// CHECK: Id 'comma' {{.*}}
// CHECK: SequenceExpression : i32
// CHECK-NEXT: BinaryExpression : number
// CHECK-NEXT: Id 'n' {{.*}}
// CHECK-NEXT: NumericLiteral : 0
// CHECK-NEXT: BinaryExpression : i32

// An any is cast to the type of the place. The ~ of it can be a BigInt, and
// it can be null if the place accepts that.
function casts(a: any, i: i32, nullable: ?i32): void {
  i = ~a;
  nullable = a;
}
// CHECK: Id 'casts' {{.*}}
// CHECK: ImplicitCheckedCast : i32
// CHECK-NEXT: UnaryExpression : any
// CHECK-NEXT: Id 'a' {{.*}}
// CHECK: ImplicitCheckedCast : %union.{{[0-9]+}}
// CHECK-NEXT: Id 'a' {{.*}}
