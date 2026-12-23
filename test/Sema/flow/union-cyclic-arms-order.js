/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// The types of dz 01a2832c-cafc, on which TypeInfo::compare is not
// transitive. The three conditionals build the union of {v: T0}, {v: T1}
// and {v: T2} in the orders 0-1-2, 1-0-2 and 2-1-0. Its arms reach a cycle,
// so they are looping and matched as a set: the three unions are equal, and
// so are the three Box specializations assigned to b.

type T0 = {a: T2};
type T1 = {a: T2, b: T0, c: T1};
type T2 = {a: T0, b: T0, c: T0};
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function mk<T>(x: T): Box<T> { return new Box<T>(x); }

function f(c1: boolean, c2: boolean, t0: T0, t1: T1, t2: T2): void {
  const u012 = c1 ? {v: t0} : c2 ? {v: t1} : {v: t2};
  const u102 = c1 ? {v: t1} : c2 ? {v: t0} : {v: t2};
  const u210 = c1 ? {v: t2} : c2 ? {v: t1} : {v: t0};
  let b = mk(u012);
  b = mk(u102);
  b = mk(u210);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  a: %object.4
// CHECK-NEXT:})
// CHECK-NEXT:%object.3 = object({
// CHECK-NEXT:  a: %object.4
// CHECK-NEXT:  b: %object.2
// CHECK-NEXT:  c: %object.3
// CHECK-NEXT:})
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  a: %object.2
// CHECK-NEXT:  b: %object.2
// CHECK-NEXT:  c: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%function.5 = function(c1: boolean, c2: boolean, t0: %object.2, t1: %object.3, t2: %object.4): void
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  v: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  v: %object.3
// CHECK-NEXT:})
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  v: %object.4
// CHECK-NEXT:})
// CHECK-NEXT:%union.9 = union(%object.7 | %object.8)
// CHECK-NEXT:%union.10 = union(%object.6 | %object.7 | %object.8)
// CHECK-NEXT:%union.11 = union(%object.6 | %object.8)
// CHECK-NEXT:%union.12 = union(%object.7 | %object.6)
// CHECK-NEXT:%class.13 = class(Box {
// CHECK-NEXT:  %constructor: %function.15
// CHECK-NEXT:  %homeObject: %class.17
// CHECK-NEXT:  v: %union.10
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.14 = class_constructor(%class.13)
// CHECK-NEXT:%function.15 = function(this: %class.13, v: %union.10): void
// CHECK-NEXT:%function.16 = function(x: %union.10): %class.13
// CHECK-NEXT:%class.17 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'Box' Class
// CHECK-NEXT:        Decl %d.3 'mk' Var
// CHECK-NEXT:        Decl %d.4 'f' Var : %function.5
// CHECK-NEXT:        Decl %d.5 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.6 'mk' Var : %function.16
// CHECK-NEXT:        Decl %d.7 'Box' Class : %class_constructor.14
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:            Decl %d.8 'v' Parameter
// CHECK-NEXT:            Decl %d.9 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.10 'x' Parameter
// CHECK-NEXT:            Decl %d.11 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.12 'c1' Parameter : boolean
// CHECK-NEXT:            Decl %d.13 'c2' Parameter : boolean
// CHECK-NEXT:            Decl %d.14 't0' Parameter : %object.2
// CHECK-NEXT:            Decl %d.15 't1' Parameter : %object.3
// CHECK-NEXT:            Decl %d.16 't2' Parameter : %object.4
// CHECK-NEXT:            Decl %d.17 'u012' Const : %union.10
// CHECK-NEXT:            Decl %d.18 'u102' Const : %union.10
// CHECK-NEXT:            Decl %d.19 'u210' Const : %union.10
// CHECK-NEXT:            Decl %d.20 'b' Let : %class.13
// CHECK-NEXT:            Decl %d.21 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:            Decl %d.22 'x' Parameter : %union.10
// CHECK-NEXT:            Decl %d.23 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.24 'v' Parameter : %union.10
// CHECK-NEXT:            Decl %d.25 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T0'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T2'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T1'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T2'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T1'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T2'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'Box' [D:E:%d.7 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.10
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.15
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.15
// CHECK-NEXT:                        Id 'v' [D:E:%d.24 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.10
// CHECK-NEXT:                                    MemberExpression : %union.10
// CHECK-NEXT:                                        ThisExpression : %class.13
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.24 'v'] : %union.10
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression
// CHECK-NEXT:                        Id 'v' [D:E:%d.8 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.8 'v']
// CHECK-NEXT:        FunctionDeclaration : %function.16
// CHECK-NEXT:            Id 'mk' [D:E:%d.6 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.22 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.13
// CHECK-NEXT:                        Id 'Box' [D:E:%d.7 'Box'] : %class_constructor.14
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.22 'x'] : %union.10
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration
// CHECK-NEXT:            Id 'mk' [D:E:%d.3 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.10 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression
// CHECK-NEXT:                        Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.10 'x']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.4 'f']
// CHECK-NEXT:            Id 'c1' [D:E:%d.12 'c1']
// CHECK-NEXT:            Id 'c2' [D:E:%d.13 'c2']
// CHECK-NEXT:            Id 't0' [D:E:%d.14 't0']
// CHECK-NEXT:            Id 't1' [D:E:%d.15 't1']
// CHECK-NEXT:            Id 't2' [D:E:%d.16 't2']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.10
// CHECK-NEXT:                            Id 'c1' [D:E:%d.12 'c1'] : boolean
// CHECK-NEXT:                            ConditionalExpression : %union.9
// CHECK-NEXT:                                Id 'c2' [D:E:%d.13 'c2'] : boolean
// CHECK-NEXT:                                ObjectExpression : %object.8
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't2' [D:E:%d.16 't2'] : %object.4
// CHECK-NEXT:                                ObjectExpression : %object.7
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't1' [D:E:%d.15 't1'] : %object.3
// CHECK-NEXT:                            ObjectExpression : %object.6
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 't0' [D:E:%d.14 't0'] : %object.2
// CHECK-NEXT:                        Id 'u012' [D:E:%d.17 'u012']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.10
// CHECK-NEXT:                            Id 'c1' [D:E:%d.12 'c1'] : boolean
// CHECK-NEXT:                            ConditionalExpression : %union.11
// CHECK-NEXT:                                Id 'c2' [D:E:%d.13 'c2'] : boolean
// CHECK-NEXT:                                ObjectExpression : %object.8
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't2' [D:E:%d.16 't2'] : %object.4
// CHECK-NEXT:                                ObjectExpression : %object.6
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't0' [D:E:%d.14 't0'] : %object.2
// CHECK-NEXT:                            ObjectExpression : %object.7
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 't1' [D:E:%d.15 't1'] : %object.3
// CHECK-NEXT:                        Id 'u102' [D:E:%d.18 'u102']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.10
// CHECK-NEXT:                            Id 'c1' [D:E:%d.12 'c1'] : boolean
// CHECK-NEXT:                            ConditionalExpression : %union.12
// CHECK-NEXT:                                Id 'c2' [D:E:%d.13 'c2'] : boolean
// CHECK-NEXT:                                ObjectExpression : %object.6
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't0' [D:E:%d.14 't0'] : %object.2
// CHECK-NEXT:                                ObjectExpression : %object.7
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't1' [D:E:%d.15 't1'] : %object.3
// CHECK-NEXT:                            ObjectExpression : %object.8
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 't2' [D:E:%d.16 't2'] : %object.4
// CHECK-NEXT:                        Id 'u210' [D:E:%d.19 'u210']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.13
// CHECK-NEXT:                            Id 'mk' [D:E:%d.6 'mk'] : %function.16
// CHECK-NEXT:                            Id 'u012' [D:E:%d.17 'u012'] : %union.10
// CHECK-NEXT:                        Id 'b' [D:E:%d.20 'b']
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : %class.13
// CHECK-NEXT:                        Id 'b' [D:E:%d.20 'b'] : %class.13
// CHECK-NEXT:                        CallExpression : %class.13
// CHECK-NEXT:                            Id 'mk' [D:E:%d.6 'mk'] : %function.16
// CHECK-NEXT:                            Id 'u102' [D:E:%d.18 'u102'] : %union.10
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : %class.13
// CHECK-NEXT:                        Id 'b' [D:E:%d.20 'b'] : %class.13
// CHECK-NEXT:                        CallExpression : %class.13
// CHECK-NEXT:                            Id 'mk' [D:E:%d.6 'mk'] : %function.16
// CHECK-NEXT:                            Id 'u210' [D:E:%d.19 'u210'] : %union.10
