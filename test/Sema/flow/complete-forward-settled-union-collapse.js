/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// U = T | T2 collapses to one class once T and T2 specialize to the same C<H>,
// and the collapse installs an alias link from U; V and A share U's raw union.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class C<X> {}
class D<X> {}
type U = T | T2;
type V = U;
type A = U;
type H = [V, A];
type T = C<H>;
type T2 = C<H>;
type P = D<A>;
type Q = D<V>;
function f(u: U, v: V, a: A, h: H, t: T, t2: T2, p: P, q: Q): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class.2 = class(C {
// CHECK-NEXT:  %homeObject: %class.8
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.3 = tuple(%class.2, %class.2)
// CHECK-NEXT:%class.4 = class(D {
// CHECK-NEXT:  %homeObject: %class.9
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.5 = class_constructor(%class.2)
// CHECK-NEXT:%class_constructor.6 = class_constructor(%class.4)
// CHECK-NEXT:%function.7 = function(u: %class.2, v: %class.2, a: %class.2, h: %tuple.3, t: %class.2, t2: %class.2, p: %class.4, q: %class.4): void
// CHECK-NEXT:%class.8 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.9 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'C' Class
// CHECK-NEXT:        Decl %d.3 'D' Class
// CHECK-NEXT:        Decl %d.4 'f' Var : %function.7
// CHECK-NEXT:        Decl %d.5 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.6 'C' Class : %class_constructor.5
// CHECK-NEXT:        Decl %d.7 'D' Class : %class_constructor.6
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.8 'u' Parameter : %class.2
// CHECK-NEXT:            Decl %d.9 'v' Parameter : %class.2
// CHECK-NEXT:            Decl %d.10 'a' Parameter : %class.2
// CHECK-NEXT:            Decl %d.11 'h' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.12 't' Parameter : %class.2
// CHECK-NEXT:            Decl %d.13 't2' Parameter : %class.2
// CHECK-NEXT:            Decl %d.14 'p' Parameter : %class.4
// CHECK-NEXT:            Decl %d.15 'q' Parameter : %class.4
// CHECK-NEXT:            Decl %d.16 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'C' [D:E:%d.6 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'C' [D:E:%d.2 'C']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'D' [D:E:%d.7 'D']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'D' [D:E:%d.3 'D']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'T'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'T2'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'V'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'H'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'V'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'C'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'H'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T2'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'C'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'H'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'P'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Q'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'D'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'V'
// CHECK-NEXT:        FunctionDeclaration : %function.7
// CHECK-NEXT:            Id 'f' [D:E:%d.4 'f']
// CHECK-NEXT:            Id 'u' [D:E:%d.8 'u']
// CHECK-NEXT:            Id 'v' [D:E:%d.9 'v']
// CHECK-NEXT:            Id 'a' [D:E:%d.10 'a']
// CHECK-NEXT:            Id 'h' [D:E:%d.11 'h']
// CHECK-NEXT:            Id 't' [D:E:%d.12 't']
// CHECK-NEXT:            Id 't2' [D:E:%d.13 't2']
// CHECK-NEXT:            Id 'p' [D:E:%d.14 'p']
// CHECK-NEXT:            Id 'q' [D:E:%d.15 'q']
// CHECK-NEXT:            BlockStatement
