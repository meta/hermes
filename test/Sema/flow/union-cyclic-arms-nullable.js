/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// Valid programs of dz 01a28b21-3cee. ?L, with L = null | {next: L}, is a
// union with a looping arm, so a type that reaches it reaches a cycle and is
// never sorted: [A2], {v: ?L}. Sorting them used to compare a union with
// looping arms and assert "recursive unions are not comparable".

type L = null | {next: L};
type A2 = ?L;
type A10 = [A2] | [?{}];

type L2 = null | {next: L2};
function f(c: boolean, l: ?L2, o: ?{}): void {
  const u = c ? {v: l} : {v: o};
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(void | null | %object.8)
// CHECK-NEXT:%union.3 = union(void | null | %object.9)
// CHECK-NEXT:%function.4 = function(c: boolean, l: %union.2, o: %union.3): void
// CHECK-NEXT:%object.5 = object({
// CHECK-NEXT:  v: %union.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  v: %union.3
// CHECK-NEXT:})
// CHECK-NEXT:%union.7 = union(%object.6 | %object.5)
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  next: %union.10
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:})
// CHECK-NEXT:%union.10 = union(null | %object.8)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.4
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'c' Parameter : boolean
// CHECK-NEXT:            Decl %d.5 'l' Parameter : %union.2
// CHECK-NEXT:            Decl %d.6 'o' Parameter : %union.3
// CHECK-NEXT:            Decl %d.7 'u' Const : %union.7
// CHECK-NEXT:            Decl %d.8 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'next'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'L'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A2'
// CHECK-NEXT:            NullableTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'L'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A10'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A2'
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    NullableTypeAnnotation
// CHECK-NEXT:                        ObjectTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L2'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'next'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'L2'
// CHECK-NEXT:        FunctionDeclaration : %function.4
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'c' [D:E:%d.4 'c']
// CHECK-NEXT:            Id 'l' [D:E:%d.5 'l']
// CHECK-NEXT:            Id 'o' [D:E:%d.6 'o']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.7
// CHECK-NEXT:                            Id 'c' [D:E:%d.4 'c'] : boolean
// CHECK-NEXT:                            ObjectExpression : %object.6
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'o' [D:E:%d.6 'o'] : %union.3
// CHECK-NEXT:                            ObjectExpression : %object.5
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'l' [D:E:%d.5 'l'] : %union.2
// CHECK-NEXT:                        Id 'u' [D:E:%d.7 'u']
