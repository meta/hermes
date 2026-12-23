/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// The generic alias chain A<X> = X, B<Y> = A<Y>: the second pass of B<S> in
// GenericExpansionDone needs the frame of its target to finish first. B<S> is
// used from several places that share K.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type A<X> = X;
type B<Y> = A<Y>;
type S = {+v: number};
type K = {+p: B<S>, +q: B<S>};
type Start = K | string;
type L = {+r: B<S>, +k: K} | null;
function f(s: Start, l: L, b: B<S>): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  +v: number
// CHECK-NEXT:})
// CHECK-NEXT:%union.3 = union(string | %object.6)
// CHECK-NEXT:%union.4 = union(null | %object.7)
// CHECK-NEXT:%function.5 = function(s: %union.3, l: %union.4, b: %object.2): void
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  +p: %object.2
// CHECK-NEXT:  +q: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  +r: %object.2
// CHECK-NEXT:  +k: %object.6
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.5
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 's' Parameter : %union.3
// CHECK-NEXT:            Decl %d.5 'l' Parameter : %union.4
// CHECK-NEXT:            Decl %d.6 'b' Parameter : %object.2
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'X'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'B'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'A'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'Y'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'S'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'p'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'B'
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'S'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'q'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'B'
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'S'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'K'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'r'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'B'
// CHECK-NEXT:                            TypeParameterInstantiation
// CHECK-NEXT:                                GenericTypeAnnotation
// CHECK-NEXT:                                    Id 'S'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'k'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'K'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.4 's']
// CHECK-NEXT:            Id 'l' [D:E:%d.5 'l']
// CHECK-NEXT:            Id 'b' [D:E:%d.6 'b']
// CHECK-NEXT:            BlockStatement
