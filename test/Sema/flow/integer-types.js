/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheckOrRegen --match-full-lines %s

'use strict';

// The integer types i32 and u32, and unions of them. They absorb the literals
// in their range.
type Nullable = ?i32;
type OrString = u32 | string;
type Absorbed = i32 | 5 | -2147483648 | 2147483647;
type AbsorbedU = 0 | u32 | 4294967295;
type WithAny = i32 | any;
type WithPointer = u32 | c_ptr;

function decls(
  i: i32,
  u: u32,
  n: Nullable,
  s: OrString,
  a: Absorbed,
  b: AbsorbedU,
  w: WithAny,
  p: WithPointer,
): void {}

// A cast of a literal is one to the integer type, if that is the only type with
// numbers in the union.
function literals(p: WithPointer, s: OrString): void {
  p = -0;
  s = -0;
}

// Unions that the checker computes become a number if an integer type is next
// to another number type, in any order.
function computed(c: boolean, i: i32, u: u32, n: number, o: ?u32): void {
  let x1 = c ? i : u;
  let x2 = c ? u : i;
  let x3 = c ? i : 0.5;
  let x4 = c ? -1 : u;
  let x5 = c ? i : n;
  let x6 = c ? i : 5;
  let x7 = c ? 5 : u;
  let x8 = c ? i : 'a';
  let x9 = c ? (c ? i : 'a') : u;
  let x10 = o ?? 7;
  let x11 = o || -1;
  let x12 = c && i;
}

// So does a union with a type parameter.
type WithU32<T> = T | u32;
function generic(
  a: WithU32<number>,
  b: WithU32<i32>,
  c: WithU32<u32>,
  d: WithU32<string>,
  e: WithU32<7>,
  f: WithU32<-7>,
): void {}

class C<T> {
  x: T | i32;
  constructor(x: T) {
    this.x = x;
  }
}
new C<string>('a').x;
new C<number>(1.5).x;

// i32 and u32 are subtypes of number.
function flows(i: i32, u: u32, o: ?i32, t: {+x: i32}, g: (x: number) => u32) {
  let n: number = i;
  n = u;
  let m: ?number = o;
  let s: number | string = u;
  let r: {+x: number} = t;
  let h: (x: i32) => number = g;
  let z: any = i;
}

// Integer literals flow into them with a cast, in every kind of place.
let i1: i32 = 2147483647;
let u1: u32 = 4294967295;
let o1: ?i32 = -2147483648;
let t1: [i32, u32] = [-1, -0];
let r1: {x: i32, y: {z: u32}} = {x: -1, y: {z: 1}};
let k1: {[string]: i32} = {['a']: -1};
function call(i: i32, u: u32 = 5): u32 {
  call(-1, 1);
  return 1;
}
class F {
  f: i32 = -1;
  static g: u32 = 1;
}
i1 = -1;
o1 = 1;
new F().f = -2;

// So does any, with a check, and a nullable type.
let any1: any = 1;
i1 = any1;
i1 = o1;

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(void | null | i32)
// CHECK-NEXT:%union.3 = union(string | u32)
// CHECK-NEXT:%union.4 = union(i32 | any)
// CHECK-NEXT:%union.5 = union(c_ptr | u32)
// CHECK-NEXT:%class.6 = class(F {
// CHECK-NEXT:  %homeObject: %class.35
// CHECK-NEXT:  %staticObject: %class.36
// CHECK-NEXT:  f: i32
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.7 = class_constructor(%class.6)
// CHECK-NEXT:%tuple.8 = tuple(i32, u32)
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  x: i32
// CHECK-NEXT:  y: %object.34
// CHECK-NEXT:})
// CHECK-NEXT:%object.10 = object({
// CHECK-NEXT:  [string]: i32
// CHECK-NEXT:})
// CHECK-NEXT:%function.11 = function(i: i32, u: u32, n: %union.2, s: %union.3, a: i32, b: u32, w: %union.4, p: %union.5): void
// CHECK-NEXT:%function.12 = function(p: %union.5, s: %union.3): void
// CHECK-NEXT:%union.13 = union(void | null | u32)
// CHECK-NEXT:%function.14 = function(c: boolean, i: i32, u: u32, n: number, o: %union.13): void
// CHECK-NEXT:%function.15 = function(a: number, b: number, c: u32, d: %union.3, e: u32, f: number): void
// CHECK-NEXT:%object.16 = object({
// CHECK-NEXT:  +x: i32
// CHECK-NEXT:})
// CHECK-NEXT:%function.17 = function(x: number): u32
// CHECK-NEXT:%function.18 = function(i: i32, u: u32, o: %union.2, t: %object.16, g: %function.17): any
// CHECK-NEXT:%function.19 = function(i: i32, u?: u32): u32
// CHECK-NEXT:%union.20 = union(i32 | "a")
// CHECK-NEXT:%union.21 = union(string | i32)
// CHECK-NEXT:%union.22 = union(number | "a")
// CHECK-NEXT:%union.23 = union(string | number)
// CHECK-NEXT:%union.24 = union(boolean | i32)
// CHECK-NEXT:%class.25 = class(C {
// CHECK-NEXT:  %constructor: %function.27
// CHECK-NEXT:  %homeObject: %class.37
// CHECK-NEXT:  x: %union.21
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.26 = class_constructor(%class.25)
// CHECK-NEXT:%function.27 = function(this: %class.25, x: string): void
// CHECK-NEXT:%class.28 = class(C {
// CHECK-NEXT:  %constructor: %function.30
// CHECK-NEXT:  %homeObject: %class.38
// CHECK-NEXT:  x: number
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.29 = class_constructor(%class.28)
// CHECK-NEXT:%function.30 = function(this: %class.28, x: number): void
// CHECK-NEXT:%union.31 = union(void | null | number)
// CHECK-NEXT:%object.32 = object({
// CHECK-NEXT:  +x: number
// CHECK-NEXT:})
// CHECK-NEXT:%function.33 = function(x: i32): number
// CHECK-NEXT:%object.34 = object({
// CHECK-NEXT:  z: u32
// CHECK-NEXT:})
// CHECK-NEXT:%class.35 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.36 = class( {
// CHECK-NEXT:  g: u32
// CHECK-NEXT:})
// CHECK-NEXT:%class.37 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.38 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'decls' Var : %function.11
// CHECK-NEXT:        Decl %d.3 'literals' Var : %function.12
// CHECK-NEXT:        Decl %d.4 'computed' Var : %function.14
// CHECK-NEXT:        Decl %d.5 'generic' Var : %function.15
// CHECK-NEXT:        Decl %d.6 'C' Class
// CHECK-NEXT:        Decl %d.7 'flows' Var : %function.18
// CHECK-NEXT:        Decl %d.8 'i1' Let : i32
// CHECK-NEXT:        Decl %d.9 'u1' Let : u32
// CHECK-NEXT:        Decl %d.10 'o1' Let : %union.2
// CHECK-NEXT:        Decl %d.11 't1' Let : %tuple.8
// CHECK-NEXT:        Decl %d.12 'r1' Let : %object.9
// CHECK-NEXT:        Decl %d.13 'k1' Let : %object.10
// CHECK-NEXT:        Decl %d.14 'call' Var : %function.19
// CHECK-NEXT:        Decl %d.15 'F' Class : %class_constructor.7
// CHECK-NEXT:        Decl %d.16 'any1' Let : any
// CHECK-NEXT:        Decl %d.17 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.18 'C' Class : %class_constructor.26
// CHECK-NEXT:        Decl %d.19 'C' Class : %class_constructor.29
// CHECK-NEXT:        hoistedFunction decls
// CHECK-NEXT:        hoistedFunction literals
// CHECK-NEXT:        hoistedFunction computed
// CHECK-NEXT:        hoistedFunction generic
// CHECK-NEXT:        hoistedFunction flows
// CHECK-NEXT:        hoistedFunction call
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:            Decl %d.20 'g' Const
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.21 'i' Parameter : i32
// CHECK-NEXT:            Decl %d.22 'u' Parameter : u32
// CHECK-NEXT:            Decl %d.23 'n' Parameter : %union.2
// CHECK-NEXT:            Decl %d.24 's' Parameter : %union.3
// CHECK-NEXT:            Decl %d.25 'a' Parameter : i32
// CHECK-NEXT:            Decl %d.26 'b' Parameter : u32
// CHECK-NEXT:            Decl %d.27 'w' Parameter : %union.4
// CHECK-NEXT:            Decl %d.28 'p' Parameter : %union.5
// CHECK-NEXT:            Decl %d.29 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:            Decl %d.30 'p' Parameter : %union.5
// CHECK-NEXT:            Decl %d.31 's' Parameter : %union.3
// CHECK-NEXT:            Decl %d.32 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.33 'c' Parameter : boolean
// CHECK-NEXT:            Decl %d.34 'i' Parameter : i32
// CHECK-NEXT:            Decl %d.35 'u' Parameter : u32
// CHECK-NEXT:            Decl %d.36 'n' Parameter : number
// CHECK-NEXT:            Decl %d.37 'o' Parameter : %union.13
// CHECK-NEXT:            Decl %d.38 'x1' Let : number
// CHECK-NEXT:            Decl %d.39 'x2' Let : number
// CHECK-NEXT:            Decl %d.40 'x3' Let : number
// CHECK-NEXT:            Decl %d.41 'x4' Let : number
// CHECK-NEXT:            Decl %d.42 'x5' Let : number
// CHECK-NEXT:            Decl %d.43 'x6' Let : i32
// CHECK-NEXT:            Decl %d.44 'x7' Let : u32
// CHECK-NEXT:            Decl %d.45 'x8' Let : %union.21
// CHECK-NEXT:            Decl %d.46 'x9' Let : %union.23
// CHECK-NEXT:            Decl %d.47 'x10' Let : u32
// CHECK-NEXT:            Decl %d.48 'x11' Let : number
// CHECK-NEXT:            Decl %d.49 'x12' Let : %union.24
// CHECK-NEXT:            Decl %d.50 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.51 'a' Parameter : number
// CHECK-NEXT:            Decl %d.52 'b' Parameter : number
// CHECK-NEXT:            Decl %d.53 'c' Parameter : u32
// CHECK-NEXT:            Decl %d.54 'd' Parameter : %union.3
// CHECK-NEXT:            Decl %d.55 'e' Parameter : u32
// CHECK-NEXT:            Decl %d.56 'f' Parameter : number
// CHECK-NEXT:            Decl %d.57 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:            Decl %d.58 'x' Parameter
// CHECK-NEXT:            Decl %d.59 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11
// CHECK-NEXT:            Decl %d.60 'i' Parameter : i32
// CHECK-NEXT:            Decl %d.61 'u' Parameter : u32
// CHECK-NEXT:            Decl %d.62 'o' Parameter : %union.2
// CHECK-NEXT:            Decl %d.63 't' Parameter : %object.16
// CHECK-NEXT:            Decl %d.64 'g' Parameter : %function.17
// CHECK-NEXT:            Decl %d.65 'n' Let : number
// CHECK-NEXT:            Decl %d.66 'm' Let : %union.31
// CHECK-NEXT:            Decl %d.67 's' Let : %union.23
// CHECK-NEXT:            Decl %d.68 'r' Let : %object.32
// CHECK-NEXT:            Decl %d.69 'h' Let : %function.33
// CHECK-NEXT:            Decl %d.70 'z' Let : any
// CHECK-NEXT:            Decl %d.71 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.12
// CHECK-NEXT:            Decl %d.72 'i' Parameter : i32
// CHECK-NEXT:            Decl %d.73 'u' Parameter : u32
// CHECK-NEXT:            Decl %d.74 'arguments' Var Arguments
// CHECK-NEXT:            Scope %s.13
// CHECK-NEXT:            Scope %s.14
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.15
// CHECK-NEXT:            Decl %d.75 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.16
// CHECK-NEXT:            Decl %d.76 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.17
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.18
// CHECK-NEXT:            Decl %d.77 'x' Parameter : string
// CHECK-NEXT:            Decl %d.78 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.19
// CHECK-NEXT:            Decl %d.79 'x' Parameter : number
// CHECK-NEXT:            Decl %d.80 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            StringLiteral : "use strict"
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Nullable'
// CHECK-NEXT:            NullableTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'i32'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'OrString'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'u32'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Absorbed'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'i32'
// CHECK-NEXT:                NumberLiteralTypeAnnotation
// CHECK-NEXT:                NumberLiteralTypeAnnotation
// CHECK-NEXT:                NumberLiteralTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'AbsorbedU'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                NumberLiteralTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'u32'
// CHECK-NEXT:                NumberLiteralTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'WithAny'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'i32'
// CHECK-NEXT:                AnyTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'WithPointer'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'u32'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'c_ptr'
// CHECK-NEXT:        FunctionDeclaration : %function.11
// CHECK-NEXT:            Id 'decls' [D:E:%d.2 'decls']
// CHECK-NEXT:            Id 'i' [D:E:%d.21 'i']
// CHECK-NEXT:            Id 'u' [D:E:%d.22 'u']
// CHECK-NEXT:            Id 'n' [D:E:%d.23 'n']
// CHECK-NEXT:            Id 's' [D:E:%d.24 's']
// CHECK-NEXT:            Id 'a' [D:E:%d.25 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.26 'b']
// CHECK-NEXT:            Id 'w' [D:E:%d.27 'w']
// CHECK-NEXT:            Id 'p' [D:E:%d.28 'p']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:        FunctionDeclaration : %function.12
// CHECK-NEXT:            Id 'literals' [D:E:%d.3 'literals']
// CHECK-NEXT:            Id 'p' [D:E:%d.30 'p']
// CHECK-NEXT:            Id 's' [D:E:%d.31 's']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : %union.5
// CHECK-NEXT:                        Id 'p' [D:E:%d.30 'p'] : %union.5
// CHECK-NEXT:                        ImplicitCheckedCast : %union.5
// CHECK-NEXT:                            NumericLiteral : 0
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : u32
// CHECK-NEXT:                        Id 's' [D:E:%d.31 's'] : %union.3
// CHECK-NEXT:                        ImplicitCheckedCast : u32
// CHECK-NEXT:                            NumericLiteral : 0
// CHECK-NEXT:        FunctionDeclaration : %function.14
// CHECK-NEXT:            Id 'computed' [D:E:%d.4 'computed']
// CHECK-NEXT:            Id 'c' [D:E:%d.33 'c']
// CHECK-NEXT:            Id 'i' [D:E:%d.34 'i']
// CHECK-NEXT:            Id 'u' [D:E:%d.35 'u']
// CHECK-NEXT:            Id 'n' [D:E:%d.36 'n']
// CHECK-NEXT:            Id 'o' [D:E:%d.37 'o']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : number
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'u' [D:E:%d.35 'u'] : u32
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x1' [D:E:%d.38 'x1']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : number
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                            Id 'u' [D:E:%d.35 'u'] : u32
// CHECK-NEXT:                        Id 'x2' [D:E:%d.39 'x2']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : number
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            NumericLiteral : 0.5
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x3' [D:E:%d.40 'x3']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : number
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'u' [D:E:%d.35 'u'] : u32
// CHECK-NEXT:                            NumericLiteral : -1
// CHECK-NEXT:                        Id 'x4' [D:E:%d.41 'x4']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : number
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'n' [D:E:%d.36 'n'] : number
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x5' [D:E:%d.42 'x5']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : i32
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            NumericLiteral : 5
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x6' [D:E:%d.43 'x6']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : u32
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'u' [D:E:%d.35 'u'] : u32
// CHECK-NEXT:                            NumericLiteral : 5
// CHECK-NEXT:                        Id 'x7' [D:E:%d.44 'x7']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.20
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            StringLiteral : "a"
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x8' [D:E:%d.45 'x8']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.22
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'u' [D:E:%d.35 'u'] : u32
// CHECK-NEXT:                            ConditionalExpression : %union.20
// CHECK-NEXT:                                Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                                StringLiteral : "a"
// CHECK-NEXT:                                Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x9' [D:E:%d.46 'x9']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        LogicalExpression : u32
// CHECK-NEXT:                            Id 'o' [D:E:%d.37 'o'] : %union.13
// CHECK-NEXT:                            NumericLiteral : 7
// CHECK-NEXT:                        Id 'x10' [D:E:%d.47 'x10']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        LogicalExpression : number
// CHECK-NEXT:                            Id 'o' [D:E:%d.37 'o'] : %union.13
// CHECK-NEXT:                            NumericLiteral : -1
// CHECK-NEXT:                        Id 'x11' [D:E:%d.48 'x11']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        LogicalExpression : %union.24
// CHECK-NEXT:                            Id 'c' [D:E:%d.33 'c'] : boolean
// CHECK-NEXT:                            Id 'i' [D:E:%d.34 'i'] : i32
// CHECK-NEXT:                        Id 'x12' [D:E:%d.49 'x12']
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'WithU32'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'T'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'u32'
// CHECK-NEXT:        FunctionDeclaration : %function.15
// CHECK-NEXT:            Id 'generic' [D:E:%d.5 'generic']
// CHECK-NEXT:            Id 'a' [D:E:%d.51 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.52 'b']
// CHECK-NEXT:            Id 'c' [D:E:%d.53 'c']
// CHECK-NEXT:            Id 'd' [D:E:%d.54 'd']
// CHECK-NEXT:            Id 'e' [D:E:%d.55 'e']
// CHECK-NEXT:            Id 'f' [D:E:%d.56 'f']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'C' [D:E:%d.18 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.21
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                MethodDefinition : %function.27
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.27
// CHECK-NEXT:                        Id 'x' [D:E:%d.77 'x']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : string
// CHECK-NEXT:                                    MemberExpression : %union.21
// CHECK-NEXT:                                        ThisExpression : %class.25
// CHECK-NEXT:                                        Id 'x'
// CHECK-NEXT:                                    Id 'x' [D:E:%d.77 'x'] : string
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'C' [D:E:%d.19 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : number
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                MethodDefinition : %function.30
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.30
// CHECK-NEXT:                        Id 'x' [D:E:%d.79 'x']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : number
// CHECK-NEXT:                                    MemberExpression : number
// CHECK-NEXT:                                        ThisExpression : %class.28
// CHECK-NEXT:                                        Id 'x'
// CHECK-NEXT:                                    Id 'x' [D:E:%d.79 'x'] : number
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'C' [D:E:%d.6 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                MethodDefinition
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression
// CHECK-NEXT:                        Id 'x' [D:E:%d.58 'x']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'x'
// CHECK-NEXT:                                    Id 'x' [D:E:%d.58 'x']
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            MemberExpression : %union.21
// CHECK-NEXT:                NewExpression : %class.25
// CHECK-NEXT:                    Id 'C' [D:E:%d.18 'C'] : %class_constructor.26
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        StringTypeAnnotation
// CHECK-NEXT:                    StringLiteral : "a"
// CHECK-NEXT:                Id 'x'
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            MemberExpression : number
// CHECK-NEXT:                NewExpression : %class.28
// CHECK-NEXT:                    Id 'C' [D:E:%d.19 'C'] : %class_constructor.29
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:                    NumericLiteral : 1.5
// CHECK-NEXT:                Id 'x'
// CHECK-NEXT:        FunctionDeclaration : %function.18
// CHECK-NEXT:            Id 'flows' [D:E:%d.7 'flows']
// CHECK-NEXT:            Id 'i' [D:E:%d.60 'i']
// CHECK-NEXT:            Id 'u' [D:E:%d.61 'u']
// CHECK-NEXT:            Id 'o' [D:E:%d.62 'o']
// CHECK-NEXT:            Id 't' [D:E:%d.63 't']
// CHECK-NEXT:            Id 'g' [D:E:%d.64 'g']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'i' [D:E:%d.60 'i'] : i32
// CHECK-NEXT:                        Id 'n' [D:E:%d.65 'n']
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : u32
// CHECK-NEXT:                        Id 'n' [D:E:%d.65 'n'] : number
// CHECK-NEXT:                        Id 'u' [D:E:%d.61 'u'] : u32
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'o' [D:E:%d.62 'o'] : %union.2
// CHECK-NEXT:                        Id 'm' [D:E:%d.66 'm']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'u' [D:E:%d.61 'u'] : u32
// CHECK-NEXT:                        Id 's' [D:E:%d.67 's']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 't' [D:E:%d.63 't'] : %object.16
// CHECK-NEXT:                        Id 'r' [D:E:%d.68 'r']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'g' [D:E:%d.64 'g'] : %function.17
// CHECK-NEXT:                        Id 'h' [D:E:%d.69 'h']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'i' [D:E:%d.60 'i'] : i32
// CHECK-NEXT:                        Id 'z' [D:E:%d.70 'z']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    NumericLiteral : 2147483647
// CHECK-NEXT:                Id 'i1' [D:E:%d.8 'i1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ImplicitCheckedCast : u32
// CHECK-NEXT:                    NumericLiteral : 4294967295
// CHECK-NEXT:                Id 'u1' [D:E:%d.9 'u1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    NumericLiteral : -2147483648
// CHECK-NEXT:                Id 'o1' [D:E:%d.10 'o1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ArrayExpression : %tuple.8
// CHECK-NEXT:                    ImplicitCheckedCast : i32
// CHECK-NEXT:                        NumericLiteral : -1
// CHECK-NEXT:                    ImplicitCheckedCast : u32
// CHECK-NEXT:                        NumericLiteral : 0
// CHECK-NEXT:                Id 't1' [D:E:%d.11 't1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ObjectExpression : %object.9
// CHECK-NEXT:                    Property
// CHECK-NEXT:                        Id 'x'
// CHECK-NEXT:                        ImplicitCheckedCast : i32
// CHECK-NEXT:                            NumericLiteral : -1
// CHECK-NEXT:                    Property
// CHECK-NEXT:                        Id 'y'
// CHECK-NEXT:                        ObjectExpression : %object.34
// CHECK-NEXT:                            Property
// CHECK-NEXT:                                Id 'z'
// CHECK-NEXT:                                ImplicitCheckedCast : u32
// CHECK-NEXT:                                    NumericLiteral : 1
// CHECK-NEXT:                Id 'r1' [D:E:%d.12 'r1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ObjectExpression : %object.10
// CHECK-NEXT:                    Property
// CHECK-NEXT:                        StringLiteral : "a"
// CHECK-NEXT:                        ImplicitCheckedCast : i32
// CHECK-NEXT:                            NumericLiteral : -1
// CHECK-NEXT:                Id 'k1' [D:E:%d.13 'k1']
// CHECK-NEXT:        FunctionDeclaration : %function.19
// CHECK-NEXT:            Id 'call' [D:E:%d.14 'call']
// CHECK-NEXT:            Id 'i' [D:E:%d.72 'i']
// CHECK-NEXT:            AssignmentPattern
// CHECK-NEXT:                Id 'u' [D:E:%d.73 'u']
// CHECK-NEXT:                ImplicitCheckedCast : u32
// CHECK-NEXT:                    NumericLiteral : 5
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    CallExpression : u32
// CHECK-NEXT:                        Id 'call' [D:E:%d.14 'call'] : %function.19
// CHECK-NEXT:                        ImplicitCheckedCast : i32
// CHECK-NEXT:                            NumericLiteral : -1
// CHECK-NEXT:                        ImplicitCheckedCast : u32
// CHECK-NEXT:                            NumericLiteral : 1
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    ImplicitCheckedCast : u32
// CHECK-NEXT:                        NumericLiteral : 1
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'F' [D:E:%d.15 'F']
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : i32
// CHECK-NEXT:                    Id 'f'
// CHECK-NEXT:                    ImplicitCheckedCast : i32
// CHECK-NEXT:                        NumericLiteral : -1
// CHECK-NEXT:                ClassProperty : u32
// CHECK-NEXT:                    Id 'g' [D:E:%d.20 'g']
// CHECK-NEXT:                    ImplicitCheckedCast : u32
// CHECK-NEXT:                        NumericLiteral : 1
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            AssignmentExpression : i32
// CHECK-NEXT:                Id 'i1' [D:E:%d.8 'i1'] : i32
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    NumericLiteral : -1
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            AssignmentExpression : i32
// CHECK-NEXT:                Id 'o1' [D:E:%d.10 'o1'] : %union.2
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    NumericLiteral : 1
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            AssignmentExpression : i32
// CHECK-NEXT:                MemberExpression : i32
// CHECK-NEXT:                    NewExpression : %class.6
// CHECK-NEXT:                        Id 'F' [D:E:%d.15 'F'] : %class_constructor.7
// CHECK-NEXT:                    Id 'f'
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    NumericLiteral : -2
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                NumericLiteral : 1
// CHECK-NEXT:                Id 'any1' [D:E:%d.16 'any1']
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            AssignmentExpression : i32
// CHECK-NEXT:                Id 'i1' [D:E:%d.8 'i1'] : i32
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    Id 'any1' [D:E:%d.16 'any1'] : any
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            AssignmentExpression : i32
// CHECK-NEXT:                Id 'i1' [D:E:%d.8 'i1'] : i32
// CHECK-NEXT:                ImplicitCheckedCast : i32
// CHECK-NEXT:                    Id 'o1' [D:E:%d.10 'o1'] : %union.2
