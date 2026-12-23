/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// CA and CB are aliases of the forward generic class C<S>, reached from two
// paths. Their visits follow the alias to C<S> and do not put the alias on the
// path.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class C<X> {}
type S = {+v: number};
type CA = C<S>;
type CB = CA;
type K = {+p: CA, +q: CB, +s: S};
type Start = K | string;
type L = {+r: CB, +k: K} | null;
function f(s: Start, l: L, a: CA, b: CB): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class.2 = class(C {
// CHECK-NEXT:  %homeObject: %class.7
// CHECK-NEXT:})
// CHECK-NEXT:%union.3 = union(string | %object.8)
// CHECK-NEXT:%union.4 = union(null | %object.9)
// CHECK-NEXT:%class_constructor.5 = class_constructor(%class.2)
// CHECK-NEXT:%function.6 = function(s: %union.3, l: %union.4, a: %class.2, b: %class.2): void
// CHECK-NEXT:%class.7 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  +p: %class.2
// CHECK-NEXT:  +q: %class.2
// CHECK-NEXT:  +s: %object.10
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  +r: %class.2
// CHECK-NEXT:  +k: %object.8
// CHECK-NEXT:})
// CHECK-NEXT:%object.10 = object({
// CHECK-NEXT:  +v: number
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'C' Class
// CHECK-NEXT:        Decl %d.3 'f' Var : %function.6
// CHECK-NEXT:        Decl %d.4 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.5 'C' Class : %class_constructor.5
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.6 's' Parameter : %union.3
// CHECK-NEXT:            Decl %d.7 'l' Parameter : %union.4
// CHECK-NEXT:            Decl %d.8 'a' Parameter : %class.2
// CHECK-NEXT:            Decl %d.9 'b' Parameter : %class.2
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
// CHECK-NEXT:            Id 'S'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'CA'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'C'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'S'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'CB'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'CA'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'p'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'CA'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'q'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'CB'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'S'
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
// CHECK-NEXT:                            Id 'CB'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'k'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'K'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.6
// CHECK-NEXT:            Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.6 's']
// CHECK-NEXT:            Id 'l' [D:E:%d.7 'l']
// CHECK-NEXT:            Id 'a' [D:E:%d.8 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.9 'b']
// CHECK-NEXT:            BlockStatement
