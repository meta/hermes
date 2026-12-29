/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck --match-full-lines %s

'use strict';

// The types of operators on the integer types i32 and u32, where the place of
// the expression expects no type.

const P = 31;

// +, - and * keep an integer type if the other operand has the same one, or is
// a literal in its range. "Literal" means the type, so P is one, and a union of
// literals too. All others give a number.
function arithmetic(
  i: i32,
  j: i32,
  u: u32,
  v: u32,
  n: number,
  a: any,
  oneOrTwo: 1 | 2,
): void {
  let a1 = i + j;
// CHECK: Decl %d.{{[0-9]+}} 'a1' Let : i32
  let a2 = i - 1;
// CHECK: Decl %d.{{[0-9]+}} 'a2' Let : i32
  let a3 = 1 * i;
// CHECK: Decl %d.{{[0-9]+}} 'a3' Let : i32
  let a4 = i * P;
// CHECK: Decl %d.{{[0-9]+}} 'a4' Let : i32
  let a5 = i + -2147483648;
// CHECK: Decl %d.{{[0-9]+}} 'a5' Let : i32
  let a6 = i + -0;
// CHECK: Decl %d.{{[0-9]+}} 'a6' Let : i32
  let a7 = i - 2147483648;
// CHECK: Decl %d.{{[0-9]+}} 'a7' Let : number
  let a8 = i + 0.5;
// CHECK: Decl %d.{{[0-9]+}} 'a8' Let : number
  let a9 = i + oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'a9' Let : i32
  let a10 = u + v;
// CHECK: Decl %d.{{[0-9]+}} 'a10' Let : u32
  let a11 = u - 1;
// CHECK: Decl %d.{{[0-9]+}} 'a11' Let : u32
  let a12 = 4294967295 * u;
// CHECK: Decl %d.{{[0-9]+}} 'a12' Let : u32
  let a13 = u + -1;
// CHECK: Decl %d.{{[0-9]+}} 'a13' Let : number
  let a14 = u - 4294967296;
// CHECK: Decl %d.{{[0-9]+}} 'a14' Let : number
  let a15 = i + u;
// CHECK: Decl %d.{{[0-9]+}} 'a15' Let : number
  let a16 = u * i;
// CHECK: Decl %d.{{[0-9]+}} 'a16' Let : number
  let a17 = i + n;
// CHECK: Decl %d.{{[0-9]+}} 'a17' Let : number
  let a18 = n - u;
// CHECK: Decl %d.{{[0-9]+}} 'a18' Let : number
  let a19 = i + a;
// CHECK: Decl %d.{{[0-9]+}} 'a19' Let : any
  let a20 = i / 2;
// CHECK: Decl %d.{{[0-9]+}} 'a20' Let : number
  let a21 = u / v;
// CHECK: Decl %d.{{[0-9]+}} 'a21' Let : number
  let a22 = i ** 2;
// CHECK: Decl %d.{{[0-9]+}} 'a22' Let : number
  let a23 = a2 + a3 - i;
// CHECK: Decl %d.{{[0-9]+}} 'a23' Let : i32
  let a24 = P * P;
// CHECK: Decl %d.{{[0-9]+}} 'a24' Let : number
}

// % keeps u32 for a literal divisor that is not 0.
function remainder(i: i32, u: u32, v: u32): void {
  let r1 = u % 7;
// CHECK: Decl %d.{{[0-9]+}} 'r1' Let : u32
  let r2 = u % 4294967295;
// CHECK: Decl %d.{{[0-9]+}} 'r2' Let : u32
  let r3 = u % P;
// CHECK: Decl %d.{{[0-9]+}} 'r3' Let : u32
  let r4 = u % 0;
// CHECK: Decl %d.{{[0-9]+}} 'r4' Let : number
  let r5 = u % -0;
// CHECK: Decl %d.{{[0-9]+}} 'r5' Let : number
  let r6 = u % -7;
// CHECK: Decl %d.{{[0-9]+}} 'r6' Let : number
  let r7 = u % 4294967296;
// CHECK: Decl %d.{{[0-9]+}} 'r7' Let : number
  let r8 = u % 0.5;
// CHECK: Decl %d.{{[0-9]+}} 'r8' Let : number
  let r9 = u % v;
// CHECK: Decl %d.{{[0-9]+}} 'r9' Let : number
  let r10 = i % 7;
// CHECK: Decl %d.{{[0-9]+}} 'r10' Let : number
  let r11 = 7 % u;
// CHECK: Decl %d.{{[0-9]+}} 'r11' Let : number
}

function unary(i: i32, u: u32, n: number, a: any): void {
  let u1 = -i;
// CHECK: Decl %d.{{[0-9]+}} 'u1' Let : i32
  let u2 = -u;
// CHECK: Decl %d.{{[0-9]+}} 'u2' Let : number
  let u3 = -n;
// CHECK: Decl %d.{{[0-9]+}} 'u3' Let : number
  let u4 = -P;
// CHECK: Decl %d.{{[0-9]+}} 'u4' Let : number
  let u5 = +i;
// CHECK: Decl %d.{{[0-9]+}} 'u5' Let : number
  let u6 = +u;
// CHECK: Decl %d.{{[0-9]+}} 'u6' Let : number
  let u7 = !i;
// CHECK: Decl %d.{{[0-9]+}} 'u7' Let : boolean
  let u8 = typeof u;
// CHECK: Decl %d.{{[0-9]+}} 'u8' Let : string
  let u9 = ~i;
// CHECK: Decl %d.{{[0-9]+}} 'u9' Let : i32
  let u10 = ~u;
// CHECK: Decl %d.{{[0-9]+}} 'u10' Let : i32
  let u11 = ~n;
// CHECK: Decl %d.{{[0-9]+}} 'u11' Let : number
  let u12 = ~a;
// CHECK: Decl %d.{{[0-9]+}} 'u12' Let : any
  let u13 = ~P;
// CHECK: Decl %d.{{[0-9]+}} 'u13' Let : number
  let u14 = ~(u + i);
// CHECK: Decl %d.{{[0-9]+}} 'u14' Let : i32
}

// ++ and -- keep the type of the variable.
function update(i: i32, u: u32, o: {x: i32}): void {
  let t1 = i++;
// CHECK: Decl %d.{{[0-9]+}} 't1' Let : i32
  let t2 = --i;
// CHECK: Decl %d.{{[0-9]+}} 't2' Let : i32
  let t3 = ++u;
// CHECK: Decl %d.{{[0-9]+}} 't3' Let : u32
  let t4 = u--;
// CHECK: Decl %d.{{[0-9]+}} 't4' Let : u32
  let t5 = o.x++;
// CHECK: Decl %d.{{[0-9]+}} 't5' Let : i32
}

// A bit operation has an integer type if an operand has one and the other is
// any number: the type that the result always fits.
function bitOperations(
  i: i32,
  j: i32,
  u: u32,
  v: u32,
  n: number,
  a: any,
): void {
  let b1 = i | j;
// CHECK: Decl %d.{{[0-9]+}} 'b1' Let : i32
  let b2 = i ^ (i >>> 17);
// CHECK: Decl %d.{{[0-9]+}} 'b2' Let : i32
  let b3 = u & v;
// CHECK: Decl %d.{{[0-9]+}} 'b3' Let : i32
  let b4 = u | 0;
// CHECK: Decl %d.{{[0-9]+}} 'b4' Let : i32
  let b5 = i | n;
// CHECK: Decl %d.{{[0-9]+}} 'b5' Let : i32
  let b6 = n ^ u;
// CHECK: Decl %d.{{[0-9]+}} 'b6' Let : i32
  let b7 = i | 0.5;
// CHECK: Decl %d.{{[0-9]+}} 'b7' Let : i32
  let b8 = i << 2;
// CHECK: Decl %d.{{[0-9]+}} 'b8' Let : i32
  let b9 = u << 2;
// CHECK: Decl %d.{{[0-9]+}} 'b9' Let : i32
  let b10 = u >> 1;
// CHECK: Decl %d.{{[0-9]+}} 'b10' Let : i32
  let b11 = n >> u;
// CHECK: Decl %d.{{[0-9]+}} 'b11' Let : i32
  let b12 = i >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'b12' Let : u32
  let b13 = i >>> 32;
// CHECK: Decl %d.{{[0-9]+}} 'b13' Let : u32
  let b14 = i >>> j;
// CHECK: Decl %d.{{[0-9]+}} 'b14' Let : u32
  let b15 = i >>> -1;
// CHECK: Decl %d.{{[0-9]+}} 'b15' Let : u32
  let b16 = i >>> 1.5;
// CHECK: Decl %d.{{[0-9]+}} 'b16' Let : u32
  let b17 = 5 >>> i;
// CHECK: Decl %d.{{[0-9]+}} 'b17' Let : u32
  let b18 = n >>> u;
// CHECK: Decl %d.{{[0-9]+}} 'b18' Let : u32

  // If it fits both, the type is that of the operand that is no literal.
  let c1 = i >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'c1' Let : i32
  let c2 = u >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'c2' Let : u32
  let c3 = i >>> 31;
// CHECK: Decl %d.{{[0-9]+}} 'c3' Let : i32
  let c4 = u >>> P;
// CHECK: Decl %d.{{[0-9]+}} 'c4' Let : u32
  let c5 = i & 255;
// CHECK: Decl %d.{{[0-9]+}} 'c5' Let : i32
  let c6 = u & 255;
// CHECK: Decl %d.{{[0-9]+}} 'c6' Let : u32
  let c7 = 0 & u;
// CHECK: Decl %d.{{[0-9]+}} 'c7' Let : u32
  let c8 = P & i;
// CHECK: Decl %d.{{[0-9]+}} 'c8' Let : i32
  let c9 = u & 2147483647;
// CHECK: Decl %d.{{[0-9]+}} 'c9' Let : u32
  let c10 = u & 2147483648;
// CHECK: Decl %d.{{[0-9]+}} 'c10' Let : i32
  let c11 = u & -1;
// CHECK: Decl %d.{{[0-9]+}} 'c11' Let : i32
  let c12 = u & 0.5;
// CHECK: Decl %d.{{[0-9]+}} 'c12' Let : i32

  // Without an integer type in the operands, or with any, it is as for number.
  let d1 = n | 0;
// CHECK: Decl %d.{{[0-9]+}} 'd1' Let : number
  let d2 = n >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'd2' Let : number
  let d3 = n & 255;
// CHECK: Decl %d.{{[0-9]+}} 'd3' Let : number
  let d4 = P | n;
// CHECK: Decl %d.{{[0-9]+}} 'd4' Let : number
  let d5 = ~n & P;
// CHECK: Decl %d.{{[0-9]+}} 'd5' Let : number
  let d6 = i | a;
// CHECK: Decl %d.{{[0-9]+}} 'd6' Let : number
  let d7 = a & u;
// CHECK: Decl %d.{{[0-9]+}} 'd7' Let : number
  let d8 = i << a;
// CHECK: Decl %d.{{[0-9]+}} 'd8' Let : any
  let d9 = a >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'd9' Let : any
}

// +, -, * and unary - that are directly in an operand of a bit operation count
// as integers, also if they mix the types or leave their ranges.
function operandsOfBitOperations(i: i32, u: u32, n: number, a: any): void {
  let e1 = (u + i) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'e1' Let : u32
  let e2 = (u + i) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'e2' Let : i32
  let e3 = (i * 31 + u) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'e3' Let : i32
  let e4 = (5 - -u * i) << 1;
// CHECK: Decl %d.{{[0-9]+}} 'e4' Let : i32
  let e5 = 0 | (u - i);
// CHECK: Decl %d.{{[0-9]+}} 'e5' Let : i32
  let e6 = (-u) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'e6' Let : u32
  let e7 = (i + 4294967296) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'e7' Let : i32
  let e8 = (i * 0.5) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'e8' Let : i32
  let e9 = (i + (u >>> 1)) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'e9' Let : u32
  let e10 = (u-- - i) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'e10' Let : u32
  let e11 = ((i | 0) + u) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'e11' Let : u32

  // If the result fits both types, it is the type of the integers in them, or
  // for both types the one that JS has.
  let f1 = (i + 4294967296) & 1;
// CHECK: Decl %d.{{[0-9]+}} 'f1' Let : i32
  let f2 = (-u) & 1;
// CHECK: Decl %d.{{[0-9]+}} 'f2' Let : u32
  let f3 = (-u) >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'f3' Let : u32
  let f4 = (u + i) & 255;
// CHECK: Decl %d.{{[0-9]+}} 'f4' Let : i32
  let f5 = (u + i) >>> 1;
// CHECK: Decl %d.{{[0-9]+}} 'f5' Let : u32

  // Everything else in the operand ends that, and so does any other number.
  let g1 = (u + n) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'g1' Let : number
  let g2 = (u + (i + n)) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'g2' Let : number
  let g3 = ((u + i: number)) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'g3' Let : number
  let g4 = (u / 2) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'g4' Let : number
  let g5 = (u ** i) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'g5' Let : number
  let g6 = (P + P) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'g6' Let : number
  let g7 = (i + a) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'g7' Let : number
  let g8 = (+i) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'g8' Let : number
}

// A union of integer literals counts as a literal if all of them are in the
// range, as in c ? 1 : 0.
function literalUnions(
  c: boolean,
  i: i32,
  u: u32,
  n: number,
  oneOrTwo: 1 | 2,
  minusOneOrZero: -1 | 0,
  bigOrZero: 4294967295 | 0,
  wide: -1 | 4294967295,
  oneOrHalf: 1 | 0.5,
): void {
  let l1 = i + (c ? 1 : 0);
// CHECK: Decl %d.{{[0-9]+}} 'l1' Let : i32
  let l2 = (c ? 1 : 0) - u;
// CHECK: Decl %d.{{[0-9]+}} 'l2' Let : u32
  let l3 = i * minusOneOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'l3' Let : i32
  let l4 = u + bigOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'l4' Let : u32
  let l5 = u + minusOneOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'l5' Let : number
  let l6 = i + bigOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'l6' Let : number
  let l7 = i - wide;
// CHECK: Decl %d.{{[0-9]+}} 'l7' Let : number
  let l8 = u * oneOrHalf;
// CHECK: Decl %d.{{[0-9]+}} 'l8' Let : number
  let l9 = oneOrTwo + oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'l9' Let : number
  let l10 = oneOrTwo - n;
// CHECK: Decl %d.{{[0-9]+}} 'l10' Let : number
  // The divisor of % is a single literal.
  let p1 = u % oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'p1' Let : number
  let p2 = oneOrTwo % 2;
// CHECK: Decl %d.{{[0-9]+}} 'p2' Let : number
  // In an operand of a bit operation.
  let q1 = i | oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'q1' Let : i32
  let q2 = oneOrTwo >>> u;
// CHECK: Decl %d.{{[0-9]+}} 'q2' Let : u32
  let q3 = (u + i + (c ? 1 : 0)) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'q3' Let : u32
  let q4 = (bigOrZero - (u + i)) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'q4' Let : i32
  let q5 = -(minusOneOrZero * (u + i)) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'q5' Let : u32
  let q6 = (u + i + oneOrHalf) >>> 0;
// CHECK: Decl %d.{{[0-9]+}} 'q6' Let : number
  let q7 = (u + i + wide) | 0;
// CHECK: Decl %d.{{[0-9]+}} 'q7' Let : number
  let q8 = oneOrTwo | n;
// CHECK: Decl %d.{{[0-9]+}} 'q8' Let : number
  // Where the value decides which types the result fits, all of them must.
  let v1 = i >>> oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'v1' Let : i32
  let v2 = u >>> oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'v2' Let : u32
  let v3 = i >>> (c ? 1 : 0);
// CHECK: Decl %d.{{[0-9]+}} 'v3' Let : u32
  let v4 = i >>> (c ? 31 : 32);
// CHECK: Decl %d.{{[0-9]+}} 'v4' Let : u32
  let v5 = u & oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'v5' Let : u32
  let v6 = bigOrZero & u;
// CHECK: Decl %d.{{[0-9]+}} 'v6' Let : i32
  let v7 = oneOrTwo & i;
// CHECK: Decl %d.{{[0-9]+}} 'v7' Let : i32
  let v8 = u & minusOneOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'v8' Let : i32
  let v9 = u & oneOrHalf;
// CHECK: Decl %d.{{[0-9]+}} 'v9' Let : i32
  // Comparisons.
  let w1 = i === minusOneOrZero;
// CHECK: Decl %d.{{[0-9]+}} 'w1' Let : boolean
  let w2 = bigOrZero !== u;
// CHECK: Decl %d.{{[0-9]+}} 'w2' Let : boolean
  let w3 = i < wide;
// CHECK: Decl %d.{{[0-9]+}} 'w3' Let : boolean
}

// Comparisons are possible between all number types.
function comparisons(
  i: i32,
  u: u32,
  n: number,
  o: ?i32,
  oneOrTwo: 1 | 2,
  stringOrI32: string | i32,
  aOrFive: 'a' | 5,
): void {
  let h1 = i < u;
// CHECK: Decl %d.{{[0-9]+}} 'h1' Let : boolean
  let h2 = u >= 0.5;
// CHECK: Decl %d.{{[0-9]+}} 'h2' Let : boolean
  let h3 = i === u;
// CHECK: Decl %d.{{[0-9]+}} 'h3' Let : boolean
  let h4 = u !== i;
// CHECK: Decl %d.{{[0-9]+}} 'h4' Let : boolean
  let h5 = i === n;
// CHECK: Decl %d.{{[0-9]+}} 'h5' Let : boolean
  let h6 = i === 5;
// CHECK: Decl %d.{{[0-9]+}} 'h6' Let : boolean
  let h7 = -0 !== u;
// CHECK: Decl %d.{{[0-9]+}} 'h7' Let : boolean
  let h8 = i === oneOrTwo;
// CHECK: Decl %d.{{[0-9]+}} 'h8' Let : boolean
  let h9 = i === o;
// CHECK: Decl %d.{{[0-9]+}} 'h9' Let : boolean
  let h10 = o === 5;
// CHECK: Decl %d.{{[0-9]+}} 'h10' Let : boolean
  let h11 = o == null;
// CHECK: Decl %d.{{[0-9]+}} 'h11' Let : boolean
  let h12 = aOrFive === stringOrI32;
// CHECK: Decl %d.{{[0-9]+}} 'h12' Let : boolean
}

// Other operations that take a number.
function others(
  i: i32,
  u: u32,
  numbers: number[],
  strings: {[number]: string},
): void {
  let m1 = numbers[i];
// CHECK: Decl %d.{{[0-9]+}} 'm1' Let : number
  let m2 = numbers[u >>> 1];
// CHECK: Decl %d.{{[0-9]+}} 'm2' Let : number
  let m3 = 'abc'[i];
// CHECK: Decl %d.{{[0-9]+}} 'm3' Let : string
  let m4 = i.toFixed(1);
// CHECK: Decl %d.{{[0-9]+}} 'm4' Let : string
  let m5 = strings[i];
// CHECK: Decl %d.{{[0-9]+}} 'm5' Let : string
  let m6 = $SHBuiltin.fastArrayPop(numbers, i);
// CHECK: Decl %d.{{[0-9]+}} 'm6' Let : %union.{{[0-9]+}}
  let m7 = `${i} ${u}`;
// CHECK: Decl %d.{{[0-9]+}} 'm7' Let : string
}
