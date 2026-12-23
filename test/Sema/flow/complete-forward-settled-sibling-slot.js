/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// X waits on the visit of B, which has finished when P, a later sibling at B's
// depth on the path, reaches X again: visits are numbered in the order they
// begin, so P does not take B's place. Settling X early changes no output
// here; the replay harness of the plan flags it.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type Start = A | number;
type A = [B, P, X];
type B = [X, A];
type X = [U, P];
type P = [X];
type U = B | string;
function f(s: Start, a: A, b: B, x: X, p: P, u: U): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(number | %tuple.3)
// CHECK-NEXT:%tuple.3 = tuple(%tuple.4, %tuple.6, %tuple.5)
// CHECK-NEXT:%tuple.4 = tuple(%tuple.5, %tuple.3)
// CHECK-NEXT:%tuple.5 = tuple(%union.7, %tuple.6)
// CHECK-NEXT:%tuple.6 = tuple(%tuple.5)
// CHECK-NEXT:%union.7 = union(string | %tuple.4)
// CHECK-NEXT:%function.8 = function(s: %union.2, a: %tuple.3, b: %tuple.4, x: %tuple.5, p: %tuple.6, u: %union.7): void

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.8
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 's' Parameter : %union.2
// CHECK-NEXT:            Decl %d.5 'a' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.6 'b' Parameter : %tuple.4
// CHECK-NEXT:            Decl %d.7 'x' Parameter : %tuple.5
// CHECK-NEXT:            Decl %d.8 'p' Parameter : %tuple.6
// CHECK-NEXT:            Decl %d.9 'u' Parameter : %union.7
// CHECK-NEXT:            Decl %d.10 'arguments' Var Arguments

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
// CHECK-NEXT:                    Id 'B'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'P'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'X'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'B'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'X'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'X'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'U'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'P'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'P'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'X'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'B'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.8
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.4 's']
// CHECK-NEXT:            Id 'a' [D:E:%d.5 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.6 'b']
// CHECK-NEXT:            Id 'x' [D:E:%d.7 'x']
// CHECK-NEXT:            Id 'p' [D:E:%d.8 'p']
// CHECK-NEXT:            Id 'u' [D:E:%d.9 'u']
// CHECK-NEXT:            BlockStatement
