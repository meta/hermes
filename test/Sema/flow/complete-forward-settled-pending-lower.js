/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// M is waiting for an enclosing region when R reaches it again from a region
// that would otherwise close without it: R must wait for the region of A too.
// Settling R early changes no output here; the replay harness of the plan
// flags it.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type Start = A | number;
type A = [M, R, M];
type M = [U, R];
type R = [M];
type U = A | string;
function f(s: Start, a: A, m: M, r: R, u: U): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(number | %tuple.3)
// CHECK-NEXT:%tuple.3 = tuple(%tuple.4, %tuple.5, %tuple.4)
// CHECK-NEXT:%tuple.4 = tuple(%union.6, %tuple.5)
// CHECK-NEXT:%tuple.5 = tuple(%tuple.4)
// CHECK-NEXT:%union.6 = union(string | %tuple.3)
// CHECK-NEXT:%function.7 = function(s: %union.2, a: %tuple.3, m: %tuple.4, r: %tuple.5, u: %union.6): void

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.7
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 's' Parameter : %union.2
// CHECK-NEXT:            Decl %d.5 'a' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.6 'm' Parameter : %tuple.4
// CHECK-NEXT:            Decl %d.7 'r' Parameter : %tuple.5
// CHECK-NEXT:            Decl %d.8 'u' Parameter : %union.6
// CHECK-NEXT:            Decl %d.9 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:                NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'M'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'R'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'M'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'M'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'U'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'R'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'R'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'M'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.7
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.4 's']
// CHECK-NEXT:            Id 'a' [D:E:%d.5 'a']
// CHECK-NEXT:            Id 'm' [D:E:%d.6 'm']
// CHECK-NEXT:            Id 'r' [D:E:%d.7 'r']
// CHECK-NEXT:            Id 'u' [D:E:%d.8 'u']
// CHECK-NEXT:            BlockStatement
