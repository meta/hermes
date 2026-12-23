/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// T = C<T> installs a temporary class while its argument is completed, and the
// alias T2 copies T's info; D<T> and D<T2> must find the same specialization.
// In the second group the walk of E<W> reaches U2, an alias of E<W>, and D<U2>
// inside E's argument: U2 copies the temporary class, D<U2> is specialized
// with it before E is, the specialization is filed again under the final
// class, and U2 is refreshed later, so D<U>, D<U2> and W's D<U2> are one
// class.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class C<X> {}
type T = C<T>;
class D<X> {}
type P = D<T>;
type T2 = T;
type Q = D<T2>;
class E<X> {}
type U = E<W>;
type W = [U2, D<U2>];
type U2 = U;
type R = D<U>;
type S = D<U2>;
function f(t: T, p: P, t2: T2, q: Q): void {}
function g(u: U, w: W, u2: U2, r: R, s: S): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class.2 = class(C {
// CHECK-NEXT:  %homeObject: %class.13
// CHECK-NEXT:})
// CHECK-NEXT:%class.3 = class(D {
// CHECK-NEXT:  %homeObject: %class.14
// CHECK-NEXT:})
// CHECK-NEXT:%class.4 = class(E {
// CHECK-NEXT:  %homeObject: %class.15
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.5 = tuple(%class.4, %class.6)
// CHECK-NEXT:%class.6 = class(D {
// CHECK-NEXT:  %homeObject: %class.16
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.7 = class_constructor(%class.2)
// CHECK-NEXT:%class_constructor.8 = class_constructor(%class.3)
// CHECK-NEXT:%class_constructor.9 = class_constructor(%class.6)
// CHECK-NEXT:%class_constructor.10 = class_constructor(%class.4)
// CHECK-NEXT:%function.11 = function(t: %class.2, p: %class.3, t2: %class.2, q: %class.3): void
// CHECK-NEXT:%function.12 = function(u: %class.4, w: %tuple.5, u2: %class.4, r: %class.6, s: %class.6): void
// CHECK-NEXT:%class.13 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.14 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.15 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.16 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'C' Class
// CHECK-NEXT:        Decl %d.3 'D' Class
// CHECK-NEXT:        Decl %d.4 'E' Class
// CHECK-NEXT:        Decl %d.5 'f' Var : %function.11
// CHECK-NEXT:        Decl %d.6 'g' Var : %function.12
// CHECK-NEXT:        Decl %d.7 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.8 'C' Class : %class_constructor.7
// CHECK-NEXT:        Decl %d.9 'D' Class : %class_constructor.8
// CHECK-NEXT:        Decl %d.10 'D' Class : %class_constructor.9
// CHECK-NEXT:        Decl %d.11 'E' Class : %class_constructor.10
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        hoistedFunction g
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.12
// CHECK-NEXT:            Decl %d.12 't' Parameter : %class.2
// CHECK-NEXT:            Decl %d.13 'p' Parameter : %class.3
// CHECK-NEXT:            Decl %d.14 't2' Parameter : %class.2
// CHECK-NEXT:            Decl %d.15 'q' Parameter : %class.3
// CHECK-NEXT:            Decl %d.16 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.13
// CHECK-NEXT:            Decl %d.17 'u' Parameter : %class.4
// CHECK-NEXT:            Decl %d.18 'w' Parameter : %tuple.5
// CHECK-NEXT:            Decl %d.19 'u2' Parameter : %class.4
// CHECK-NEXT:            Decl %d.20 'r' Parameter : %class.6
// CHECK-NEXT:            Decl %d.21 's' Parameter : %class.6
// CHECK-NEXT:            Decl %d.22 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.14
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.15
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.16
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.17

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'C' [D:E:%d.8 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'C' [D:E:%d.2 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'C'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T'
// CHECK-NEXT:        ClassDeclaration Scope %s.6
// CHECK-NEXT:            Id 'D' [D:E:%d.9 'D']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.7
// CHECK-NEXT:            Id 'D' [D:E:%d.10 'D']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'D' [D:E:%d.3 'D']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'P'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T2'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'T'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Q'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T2'
// CHECK-NEXT:        ClassDeclaration Scope %s.8
// CHECK-NEXT:            Id 'E' [D:E:%d.11 'E']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'E' [D:E:%d.4 'E']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'E'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'W'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'W'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'U2'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'D'
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'U2'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U2'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'R'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'S'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U2'
// CHECK-NEXT:        FunctionDeclaration : %function.11
// CHECK-NEXT:            Id 'f' [D:E:%d.5 'f']
// CHECK-NEXT:            Id 't' [D:E:%d.12 't']
// CHECK-NEXT:            Id 'p' [D:E:%d.13 'p']
// CHECK-NEXT:            Id 't2' [D:E:%d.14 't2']
// CHECK-NEXT:            Id 'q' [D:E:%d.15 'q']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:        FunctionDeclaration : %function.12
// CHECK-NEXT:            Id 'g' [D:E:%d.6 'g']
// CHECK-NEXT:            Id 'u' [D:E:%d.17 'u']
// CHECK-NEXT:            Id 'w' [D:E:%d.18 'w']
// CHECK-NEXT:            Id 'u2' [D:E:%d.19 'u2']
// CHECK-NEXT:            Id 'r' [D:E:%d.20 'r']
// CHECK-NEXT:            Id 's' [D:E:%d.21 's']
// CHECK-NEXT:            BlockStatement
