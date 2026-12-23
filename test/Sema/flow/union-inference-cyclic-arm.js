/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema %s | %FileCheckOrRegen %s --match-full-lines

// The constraint [T] | number is canonicalized while T is an inference
// placeholder, a leaf, so [T] is sorted. Inference then gives T the type L,
// and [T] reaches a cycle. The constraint union keeps [L] sorted (dz
// 01a29c4f-ce1c), but the conditionals' unions, which flatten it, classify
// its sorted arms again and keep [L] looping. The program uses an array
// literal, so it runs with TypedLib.

type L = {next: L};

function f<T>(t: T, cb: (x: [T] | number) => void): void {}
function g(l: L, b: boolean): void {
  f(l, x => {
    const u = b ? x : "s";
  });
}

function f2<T>(t: T, cb: (x: [T] | {a: T} | number) => void): void {}
function g2(l: L, b: boolean): void {
  f2(l, x => {
    const u = b ? x : [l];
    const w = b ? [l] : x;
  });
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  next: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%function.3 = function(l: %object.2, b: boolean): void
// CHECK-NEXT:%union.4 = union(number | %tuple.15)
// CHECK-NEXT:%function.5 = function(x: %union.4): void
// CHECK-NEXT:%union.6 = union(number | "s" | %tuple.15)
// CHECK-NEXT:%function.7 = function(x: %union.16): void
// CHECK-NEXT:%function.8 = function(t: %object.2, cb: %function.7): void
// CHECK-NEXT:%union.9 = union(number | %tuple.15 | %object.17)
// CHECK-NEXT:%function.10 = function(x: %union.9): void
// CHECK-NEXT:%class.11 = class(Array<%object.2>)
// CHECK-NEXT:%union.12 = union(number | %class.11 | %tuple.15 | %object.17)
// CHECK-NEXT:%function.13 = function(x: %union.18): void
// CHECK-NEXT:%function.14 = function(t: %object.2, cb: %function.13): void
// CHECK-NEXT:%tuple.15 = tuple(%object.2)
// CHECK-NEXT:%union.16 = union(number | %tuple.15)
// CHECK-NEXT:%object.17 = object({
// CHECK-NEXT:  a: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%union.18 = union(number | %tuple.15 | %object.17)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var
// CHECK-NEXT:        Decl %d.3 'g' Var : %function.3
// CHECK-NEXT:        Decl %d.4 'f2' Var
// CHECK-NEXT:        Decl %d.5 'g2' Var : %function.3
// CHECK-NEXT:        Decl %d.6 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.7 'f' Var : %function.8
// CHECK-NEXT:        Decl %d.8 'f2' Var : %function.14
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        hoistedFunction g
// CHECK-NEXT:        hoistedFunction f2
// CHECK-NEXT:        hoistedFunction g2
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        hoistedFunction f2
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.9 't' Parameter
// CHECK-NEXT:            Decl %d.10 'cb' Parameter
// CHECK-NEXT:            Decl %d.11 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:            Decl %d.12 'l' Parameter : %object.2
// CHECK-NEXT:            Decl %d.13 'b' Parameter : boolean
// CHECK-NEXT:            Decl %d.14 'arguments' Var Arguments
// CHECK-NEXT:        Func strict mayReachImplicitReturn
// CHECK-NEXT:            Scope %s.4
// CHECK-NEXT:                Decl %d.15 'x' Parameter : %union.4
// CHECK-NEXT:                Decl %d.16 'u' Const : %union.6
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.17 't' Parameter
// CHECK-NEXT:            Decl %d.18 'cb' Parameter
// CHECK-NEXT:            Decl %d.19 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.20 'l' Parameter : %object.2
// CHECK-NEXT:            Decl %d.21 'b' Parameter : boolean
// CHECK-NEXT:            Decl %d.22 'arguments' Var Arguments
// CHECK-NEXT:        Func strict mayReachImplicitReturn
// CHECK-NEXT:            Scope %s.7
// CHECK-NEXT:                Decl %d.23 'x' Parameter : %union.9
// CHECK-NEXT:                Decl %d.24 'u' Const : %union.12
// CHECK-NEXT:                Decl %d.25 'w' Const : %union.12
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.26 't' Parameter : %object.2
// CHECK-NEXT:            Decl %d.27 'cb' Parameter : %function.7
// CHECK-NEXT:            Decl %d.28 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.29 't' Parameter : %object.2
// CHECK-NEXT:            Decl %d.30 'cb' Parameter : %function.13
// CHECK-NEXT:            Decl %d.31 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'next'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'L'
// CHECK-NEXT:        FunctionDeclaration : %function.8
// CHECK-NEXT:            Id 'f' [D:E:%d.7 'f']
// CHECK-NEXT:            Id 't' [D:E:%d.26 't']
// CHECK-NEXT:            Id 'cb' [D:E:%d.27 'cb']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 't' [D:E:%d.9 't']
// CHECK-NEXT:            Id 'cb' [D:E:%d.10 'cb']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.3
// CHECK-NEXT:            Id 'g' [D:E:%d.3 'g']
// CHECK-NEXT:            Id 'l' [D:E:%d.12 'l']
// CHECK-NEXT:            Id 'b' [D:E:%d.13 'b']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    CallExpression : void
// CHECK-NEXT:                        Id 'f' [D:E:%d.7 'f'] : %function.8
// CHECK-NEXT:                        Id 'l' [D:E:%d.12 'l'] : %object.2
// CHECK-NEXT:                        ArrowFunctionExpression : %function.5
// CHECK-NEXT:                            Id 'x' [D:E:%d.15 'x']
// CHECK-NEXT:                            BlockStatement
// CHECK-NEXT:                                VariableDeclaration
// CHECK-NEXT:                                    VariableDeclarator
// CHECK-NEXT:                                        ConditionalExpression : %union.6
// CHECK-NEXT:                                            Id 'b' [D:E:%d.13 'b'] : boolean
// CHECK-NEXT:                                            StringLiteral : "s"
// CHECK-NEXT:                                            Id 'x' [D:E:%d.15 'x'] : %union.4
// CHECK-NEXT:                                        Id 'u' [D:E:%d.16 'u']
// CHECK-NEXT:        FunctionDeclaration : %function.14
// CHECK-NEXT:            Id 'f2' [D:E:%d.8 'f2']
// CHECK-NEXT:            Id 't' [D:E:%d.29 't']
// CHECK-NEXT:            Id 'cb' [D:E:%d.30 'cb']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration
// CHECK-NEXT:            Id 'f2' [D:E:%d.4 'f2']
// CHECK-NEXT:            Id 't' [D:E:%d.17 't']
// CHECK-NEXT:            Id 'cb' [D:E:%d.18 'cb']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.3
// CHECK-NEXT:            Id 'g2' [D:E:%d.5 'g2']
// CHECK-NEXT:            Id 'l' [D:E:%d.20 'l']
// CHECK-NEXT:            Id 'b' [D:E:%d.21 'b']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    CallExpression : void
// CHECK-NEXT:                        Id 'f2' [D:E:%d.8 'f2'] : %function.14
// CHECK-NEXT:                        Id 'l' [D:E:%d.20 'l'] : %object.2
// CHECK-NEXT:                        ArrowFunctionExpression : %function.10
// CHECK-NEXT:                            Id 'x' [D:E:%d.23 'x']
// CHECK-NEXT:                            BlockStatement
// CHECK-NEXT:                                VariableDeclaration
// CHECK-NEXT:                                    VariableDeclarator
// CHECK-NEXT:                                        ConditionalExpression : %union.12
// CHECK-NEXT:                                            Id 'b' [D:E:%d.21 'b'] : boolean
// CHECK-NEXT:                                            ArrayExpression : %class.11
// CHECK-NEXT:                                                Id 'l' [D:E:%d.20 'l'] : %object.2
// CHECK-NEXT:                                            Id 'x' [D:E:%d.23 'x'] : %union.9
// CHECK-NEXT:                                        Id 'u' [D:E:%d.24 'u']
// CHECK-NEXT:                                VariableDeclaration
// CHECK-NEXT:                                    VariableDeclarator
// CHECK-NEXT:                                        ConditionalExpression : %union.12
// CHECK-NEXT:                                            Id 'b' [D:E:%d.21 'b'] : boolean
// CHECK-NEXT:                                            Id 'x' [D:E:%d.23 'x'] : %union.9
// CHECK-NEXT:                                            ArrayExpression : %class.11
// CHECK-NEXT:                                                Id 'l' [D:E:%d.20 'l'] : %object.2
// CHECK-NEXT:                                        Id 'w' [D:E:%d.25 'w']
