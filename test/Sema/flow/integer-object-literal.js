/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck --match-full-lines %s

'use strict';

// The types of object literals with computed keys and values of the integer
// types i32 and u32.

let i: i32 = 1;
let key: string = 'a';
let cond: boolean = true;
let anyValue: any = 1;
let indexer: {[string]: i32} = {};

let integers = {['a']: i, ['b']: i};
let v1 = integers['a'];
// CHECK: Decl %d.{{[0-9]+}} 'v1' Let : i32

// A literal does not become an i32 without a cast, so the values are numbers.
let literal = {['a']: i, ['b']: -0};
let v2 = literal['a'];
// CHECK: Decl %d.{{[0-9]+}} 'v2' Let : number
let spread = {...indexer, ['b']: 5};
let v3 = spread['a'];
// CHECK: Decl %d.{{[0-9]+}} 'v3' Let : number
let inUnion = {['a']: i, ['b']: (cond ? 5 : null)};
let v4: {[string]: number | null} = inUnion;
let withString = {['a']: i, ['b']: 'b'};
let v5: {[string]: i32 | string} = withString;

// The same for the keys.
let keys1 = {[i]: 'a', [i]: 'b'};
let keys2: {[i32]: string} = keys1;
let keys3 = {[i]: 'a', [5]: 'b'};
let keys4: {[number]: string} = keys3;

// The type of any other object does not change: any absorbs the literal.
let other = {['a']: anyValue, ['b']: 'b'};
let v6 = other['a'];
// CHECK: Decl %d.{{[0-9]+}} 'v6' Let : any

// Literals that are no numbers keep their types.
let withLiteral: {[string]: i32 | 'b'} = {['a']: i, ['b']: 5, ['c']: 'b'};
let nullable: {[string]: i32 | 'b'} | null = {[key]: i, [key]: 'b'};

// With an expected type, each literal is cast.
let expected: {[string]: i32} = {['a']: i, ['b']: -0};
// CHECK: Id 'nullable' {{.*}}
// CHECK: Id 'i' {{.*}} : i32
// CHECK: ImplicitCheckedCast : i32
// CHECK-NEXT: NumericLiteral : 0
// CHECK-NEXT: Id 'expected' {{.*}}
