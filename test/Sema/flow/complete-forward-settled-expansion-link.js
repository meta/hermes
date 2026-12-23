/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// Expanding G<number> installs the alias link from T to C<number>, which turns
// T into an alias of a forward generic class.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class C<X> {}
type G<X> = C<X>;
type T = G<number>;
type U = T | string;
function f(t: T, u: U): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class.2 = class(C {
// CHECK-NEXT:  %homeObject: %class.6
// CHECK-NEXT:})
// CHECK-NEXT:%union.3 = union(string | %class.2)
// CHECK-NEXT:%class_constructor.4 = class_constructor(%class.2)
// CHECK-NEXT:%function.5 = function(t: %class.2, u: %union.3): void
// CHECK-NEXT:%class.6 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'C' Class
// CHECK-NEXT:        Decl %d.3 'f' Var : %function.5
// CHECK-NEXT:        Decl %d.4 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.5 'C' Class : %class_constructor.4
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.6 't' Parameter : %class.2
// CHECK-NEXT:            Decl %d.7 'u' Parameter : %union.3
// CHECK-NEXT:            Decl %d.8 'arguments' Var Arguments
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
// CHECK-NEXT:            Id 'G'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'C'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'X'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'G'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'T'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:            Id 't' [D:E:%d.6 't']
// CHECK-NEXT:            Id 'u' [D:E:%d.7 'u']
// CHECK-NEXT:            BlockStatement
