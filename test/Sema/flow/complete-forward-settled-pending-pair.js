/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// A and B form a cycle of tuples entered from the union Start: B waits for A,
// the cycle's entry.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type Start = A | string;
type A = [B];
type B = [A];
function f(s: Start, a: A, b: B): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(string | %tuple.3)
// CHECK-NEXT:%tuple.3 = tuple(%tuple.3)
// CHECK-NEXT:%function.4 = function(s: %union.2, a: %tuple.3, b: %tuple.3): void

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.4
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 's' Parameter : %union.2
// CHECK-NEXT:            Decl %d.5 'a' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.6 'b' Parameter : %tuple.3
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'B'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'B'
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A'
// CHECK-NEXT:        FunctionDeclaration : %function.4
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.4 's']
// CHECK-NEXT:            Id 'a' [D:E:%d.5 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.6 'b']
// CHECK-NEXT:            BlockStatement
