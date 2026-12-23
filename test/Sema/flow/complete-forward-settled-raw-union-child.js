/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// The nullable unions are first completed while an arm is still on the path,
// so they stay uncanonicalized. A type that is not canonical must not settle:
// a later visit canonicalizes it, and the fixup expects every union to be
// canonical.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type A = {+b: ??B, +n: B, +c: {+m: true}};
type B = [?((p: string) => A)];
type C = {+b: ??D, +n: D, +c: {+m: true}};
type D = [?((p: string) => C)];
function f(a: A, b: B, c: C, d: D): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  +b: %union.5
// CHECK-NEXT:  +n: %tuple.3
// CHECK-NEXT:  +c: %object.6
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.3 = tuple(%union.7)
// CHECK-NEXT:%function.4 = function(a: %object.2, b: %tuple.3, c: %object.2, d: %tuple.3): void
// CHECK-NEXT:%union.5 = union(void | null | %tuple.3)
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  +m: true
// CHECK-NEXT:})
// CHECK-NEXT:%union.7 = union(void | null | %function.8)
// CHECK-NEXT:%function.8 = function(p: string): %object.2

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.4
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'a' Parameter : %object.2
// CHECK-NEXT:            Decl %d.5 'b' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.6 'c' Parameter : %object.2
// CHECK-NEXT:            Decl %d.7 'd' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.8 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    NullableTypeAnnotation
// CHECK-NEXT:                        NullableTypeAnnotation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'B'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'n'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'B'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    ObjectTypeAnnotation
// CHECK-NEXT:                        ObjectTypeProperty
// CHECK-NEXT:                            Id 'm'
// CHECK-NEXT:                            BooleanLiteralTypeAnnotation
// CHECK-NEXT:                            Variance
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'B'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                NullableTypeAnnotation
// CHECK-NEXT:                    FunctionTypeAnnotation
// CHECK-NEXT:                        FunctionTypeParam
// CHECK-NEXT:                            Id 'p'
// CHECK-NEXT:                            StringTypeAnnotation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'A'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'C'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    NullableTypeAnnotation
// CHECK-NEXT:                        NullableTypeAnnotation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'D'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'n'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'D'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    ObjectTypeAnnotation
// CHECK-NEXT:                        ObjectTypeProperty
// CHECK-NEXT:                            Id 'm'
// CHECK-NEXT:                            BooleanLiteralTypeAnnotation
// CHECK-NEXT:                            Variance
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'D'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                NullableTypeAnnotation
// CHECK-NEXT:                    FunctionTypeAnnotation
// CHECK-NEXT:                        FunctionTypeParam
// CHECK-NEXT:                            Id 'p'
// CHECK-NEXT:                            StringTypeAnnotation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'C'
// CHECK-NEXT:        FunctionDeclaration : %function.4
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'a' [D:E:%d.4 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.5 'b']
// CHECK-NEXT:            Id 'c' [D:E:%d.6 'c']
// CHECK-NEXT:            Id 'd' [D:E:%d.7 'd']
// CHECK-NEXT:            BlockStatement
