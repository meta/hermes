/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// A parameter is omittable iff it is optional or `void` flows into its type.
// A function flows into a function type whose parameter is omittable only if
// its own parameter at that position is omittable.

function f1(x?: number): number {
  return 0;
}
function f2(x: number | void): number {
  return 0;
}
function f3(x?: number | void): number {
  return 0;
}
function f4(x: any): number {
  return 0;
}
function f5(x: mixed): number {
  return 0;
}

// An optional parameter flows into a required one, without a cast.
const a1: (x: number) => number = f1;

// A parameter omittable through `void` flows into an optional one, without a
// cast.
const a2: (x?: number) => number = f2;

// Optional `number | void` and required `number | void`, both ways, without a
// cast.
const a3: (x: number | void) => number = f3;
const a4: (x?: number | void) => number = f2;

// `void` flows into `any` and `mixed`, so these parameters are omittable and
// flow into an optional one, without a cast.
const a5: (x?: number) => number = f4;
const a6: (x?: number) => number = f5;

// Every dropped parameter is omittable: accepted, with a checked cast.
const a7: () => void = (x: number | void, y?: string): void => {};

// Every dropped parameter is omittable: a valid override.
class A {
  m(): void {}
}
class B extends A {
  m(x: number | void, y?: string): void {}
}

// A parameter omittable through `void` may override an optional one.
class C {
  m(x?: number): void {}
}
class D extends C {
  m(x: number | void): void {}
}

// Omittable parameters may be left out at a call.
f1();
f2();

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class_constructor.2 = class_constructor(%class.20)
// CHECK-NEXT:%class_constructor.3 = class_constructor(%class.21)
// CHECK-NEXT:%class_constructor.4 = class_constructor(%class.22)
// CHECK-NEXT:%class_constructor.5 = class_constructor(%class.23)
// CHECK-NEXT:%function.6 = function(this: %class.20): void
// CHECK-NEXT:%union.7 = union(void | number)
// CHECK-NEXT:%function.8 = function(this: %class.21, x: %union.7, y?: string): void
// CHECK-NEXT:%function.9 = function(this: %class.22, x?: number): void
// CHECK-NEXT:%function.10 = function(this: %class.23, x: %union.7): void
// CHECK-NEXT:%function.11 = function(x: number): number
// CHECK-NEXT:%function.12 = function(x?: number): number
// CHECK-NEXT:%function.13 = function(x: %union.7): number
// CHECK-NEXT:%function.14 = function(x?: %union.7): number
// CHECK-NEXT:%function.15 = function(): void
// CHECK-NEXT:%function.16 = function(x: any): number
// CHECK-NEXT:%function.17 = function(x: mixed): number
// CHECK-NEXT:%function.18 = function(x: %union.7, y?: string): void
// CHECK-NEXT:%union.19 = union(void | string)
// CHECK-NEXT:%class.20 = class(A {
// CHECK-NEXT:  %homeObject: %class.24
// CHECK-NEXT:})
// CHECK-NEXT:%class.21 = class(B extends %class.20 {
// CHECK-NEXT:  %homeObject: %class.25
// CHECK-NEXT:})
// CHECK-NEXT:%class.22 = class(C {
// CHECK-NEXT:  %homeObject: %class.26
// CHECK-NEXT:})
// CHECK-NEXT:%class.23 = class(D extends %class.22 {
// CHECK-NEXT:  %homeObject: %class.27
// CHECK-NEXT:})
// CHECK-NEXT:%class.24 = class( {
// CHECK-NEXT:  m [overridden]: %function.6
// CHECK-NEXT:})
// CHECK-NEXT:%class.25 = class( extends %class.24 {
// CHECK-NEXT:  m [final]: %function.8
// CHECK-NEXT:})
// CHECK-NEXT:%class.26 = class( {
// CHECK-NEXT:  m [overridden]: %function.9
// CHECK-NEXT:})
// CHECK-NEXT:%class.27 = class( extends %class.26 {
// CHECK-NEXT:  m [final]: %function.10
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f1' Var : %function.12
// CHECK-NEXT:        Decl %d.3 'f2' Var : %function.13
// CHECK-NEXT:        Decl %d.4 'f3' Var : %function.14
// CHECK-NEXT:        Decl %d.5 'f4' Var : %function.16
// CHECK-NEXT:        Decl %d.6 'f5' Var : %function.17
// CHECK-NEXT:        Decl %d.7 'a1' Const : %function.11
// CHECK-NEXT:        Decl %d.8 'a2' Const : %function.12
// CHECK-NEXT:        Decl %d.9 'a3' Const : %function.13
// CHECK-NEXT:        Decl %d.10 'a4' Const : %function.14
// CHECK-NEXT:        Decl %d.11 'a5' Const : %function.12
// CHECK-NEXT:        Decl %d.12 'a6' Const : %function.12
// CHECK-NEXT:        Decl %d.13 'a7' Const : %function.15
// CHECK-NEXT:        Decl %d.14 'A' Class : %class_constructor.2
// CHECK-NEXT:        Decl %d.15 'B' Class : %class_constructor.3
// CHECK-NEXT:        Decl %d.16 'C' Class : %class_constructor.4
// CHECK-NEXT:        Decl %d.17 'D' Class : %class_constructor.5
// CHECK-NEXT:        Decl %d.18 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f1
// CHECK-NEXT:        hoistedFunction f2
// CHECK-NEXT:        hoistedFunction f3
// CHECK-NEXT:        hoistedFunction f4
// CHECK-NEXT:        hoistedFunction f5
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.19 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.20 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:            Decl %d.21 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.22 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.23 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.24 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.25 'x' Parameter : any
// CHECK-NEXT:            Decl %d.26 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:            Decl %d.27 'x' Parameter : mixed
// CHECK-NEXT:            Decl %d.28 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11
// CHECK-NEXT:            Decl %d.29 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.30 'y' Parameter : %union.19
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.12
// CHECK-NEXT:            Decl %d.31 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.13
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.14
// CHECK-NEXT:            Decl %d.32 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.33 'y' Parameter : %union.19
// CHECK-NEXT:            Decl %d.34 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.15
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.16
// CHECK-NEXT:            Decl %d.35 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.36 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.17
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.18
// CHECK-NEXT:            Decl %d.37 'x' Parameter : %union.7
// CHECK-NEXT:            Decl %d.38 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.19

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        FunctionDeclaration : %function.12
// CHECK-NEXT:            Id 'f1' [D:E:%d.2 'f1']
// CHECK-NEXT:            Id 'x' [D:E:%d.19 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NumericLiteral : 0
// CHECK-NEXT:        FunctionDeclaration : %function.13
// CHECK-NEXT:            Id 'f2' [D:E:%d.3 'f2']
// CHECK-NEXT:            Id 'x' [D:E:%d.21 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NumericLiteral : 0
// CHECK-NEXT:        FunctionDeclaration : %function.14
// CHECK-NEXT:            Id 'f3' [D:E:%d.4 'f3']
// CHECK-NEXT:            Id 'x' [D:E:%d.23 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NumericLiteral : 0
// CHECK-NEXT:        FunctionDeclaration : %function.16
// CHECK-NEXT:            Id 'f4' [D:E:%d.5 'f4']
// CHECK-NEXT:            Id 'x' [D:E:%d.25 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NumericLiteral : 0
// CHECK-NEXT:        FunctionDeclaration : %function.17
// CHECK-NEXT:            Id 'f5' [D:E:%d.6 'f5']
// CHECK-NEXT:            Id 'x' [D:E:%d.27 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NumericLiteral : 0
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f1' [D:E:%d.2 'f1'] : %function.12
// CHECK-NEXT:                Id 'a1' [D:E:%d.7 'a1']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f2' [D:E:%d.3 'f2'] : %function.13
// CHECK-NEXT:                Id 'a2' [D:E:%d.8 'a2']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f3' [D:E:%d.4 'f3'] : %function.14
// CHECK-NEXT:                Id 'a3' [D:E:%d.9 'a3']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f2' [D:E:%d.3 'f2'] : %function.13
// CHECK-NEXT:                Id 'a4' [D:E:%d.10 'a4']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f4' [D:E:%d.5 'f4'] : %function.16
// CHECK-NEXT:                Id 'a5' [D:E:%d.11 'a5']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                Id 'f5' [D:E:%d.6 'f5'] : %function.17
// CHECK-NEXT:                Id 'a6' [D:E:%d.12 'a6']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ImplicitCheckedCast : %function.15
// CHECK-NEXT:                    ArrowFunctionExpression : %function.18
// CHECK-NEXT:                        Id 'x' [D:E:%d.29 'x']
// CHECK-NEXT:                        Id 'y' [D:E:%d.30 'y']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                Id 'a7' [D:E:%d.13 'a7']
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'A' [D:E:%d.14 'A']
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                MethodDefinition : %function.6
// CHECK-NEXT:                    Id 'm'
// CHECK-NEXT:                    FunctionExpression : %function.6
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'B' [D:E:%d.15 'B']
// CHECK-NEXT:            Id 'A' [D:E:%d.14 'A'] : %class_constructor.2
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                MethodDefinition : %function.8
// CHECK-NEXT:                    Id 'm'
// CHECK-NEXT:                    FunctionExpression : %function.8
// CHECK-NEXT:                        Id 'x' [D:E:%d.32 'x']
// CHECK-NEXT:                        Id 'y' [D:E:%d.33 'y']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'C' [D:E:%d.16 'C']
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                MethodDefinition : %function.9
// CHECK-NEXT:                    Id 'm'
// CHECK-NEXT:                    FunctionExpression : %function.9
// CHECK-NEXT:                        Id 'x' [D:E:%d.35 'x']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'D' [D:E:%d.17 'D']
// CHECK-NEXT:            Id 'C' [D:E:%d.16 'C'] : %class_constructor.4
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                MethodDefinition : %function.10
// CHECK-NEXT:                    Id 'm'
// CHECK-NEXT:                    FunctionExpression : %function.10
// CHECK-NEXT:                        Id 'x' [D:E:%d.37 'x']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            CallExpression : number
// CHECK-NEXT:                Id 'f1' [D:E:%d.2 'f1'] : %function.12
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            CallExpression : number
// CHECK-NEXT:                Id 'f2' [D:E:%d.3 'f2'] : %function.13
