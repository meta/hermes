/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// C<U> is first reached while V, an arm of U, is on the path, so U is not
// canonical yet and the class is left for a later walk; K and L reach it again
// from later roots. The test pins the output of this shape;
// complete-forward-settled-deferred-array.js fails if a class left without a
// specialization settles.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class C<X> {}
type U = V | number;
type V = {+c: C<U>} | string;
type K = {+c: C<U>};
type L = {+k: K, +v: V} | null;
function f(u: U, v: V, k: K, l: L): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(string | number | %object.4)
// CHECK-NEXT:%union.3 = union(string | %object.4)
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  +c: %class.8
// CHECK-NEXT:})
// CHECK-NEXT:%union.5 = union(null | %object.9)
// CHECK-NEXT:%class_constructor.6 = class_constructor(%class.8)
// CHECK-NEXT:%function.7 = function(u: %union.2, v: %union.3, k: %object.4, l: %union.5): void
// CHECK-NEXT:%class.8 = class(C {
// CHECK-NEXT:  %homeObject: %class.10
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  +k: %object.4
// CHECK-NEXT:  +v: %union.3
// CHECK-NEXT:})
// CHECK-NEXT:%class.10 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'C' Class
// CHECK-NEXT:        Decl %d.3 'f' Var : %function.7
// CHECK-NEXT:        Decl %d.4 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.5 'C' Class : %class_constructor.6
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.6 'u' Parameter : %union.2
// CHECK-NEXT:            Decl %d.7 'v' Parameter : %union.3
// CHECK-NEXT:            Decl %d.8 'k' Parameter : %object.4
// CHECK-NEXT:            Decl %d.9 'l' Parameter : %union.5
// CHECK-NEXT:            Decl %d.10 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'C' [D:E:%d.5 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'C' [D:E:%d.2 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'V'
// CHECK-NEXT:                NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'V'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'c'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'C'
// CHECK-NEXT:                            TypeParameterInstantiation
// CHECK-NEXT:                                GenericTypeAnnotation
// CHECK-NEXT:                                    Id 'U'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'C'
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'U'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'k'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'K'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'v'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'V'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.7
// CHECK-NEXT:            Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:            Id 'u' [D:E:%d.6 'u']
// CHECK-NEXT:            Id 'v' [D:E:%d.7 'v']
// CHECK-NEXT:            Id 'k' [D:E:%d.8 'k']
// CHECK-NEXT:            Id 'l' [D:E:%d.9 'l']
// CHECK-NEXT:            BlockStatement
