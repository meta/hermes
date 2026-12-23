/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// The walk from ?T reaches the union ?T | {+b: T} through T while ?T is on the
// path, so that union stays uncanonicalized: its visit has no event but is not
// idle, and T, which holds it, must not settle with ?T. The later walk from
// the union's own root visits T again. Settling T anyway (ignoring whether the
// visits below a frame were clean) changes no output here; the replay harness
// of the plan flags it.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type T = {+a: ?T | {+b: T}};
function f(t: T): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  +a: %union.4
// CHECK-NEXT:})
// CHECK-NEXT:%function.3 = function(t: %object.2): void
// CHECK-NEXT:%union.4 = union(void | null | %object.2 | %object.5)
// CHECK-NEXT:%object.5 = object({
// CHECK-NEXT:  +b: %object.2
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.3
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 't' Parameter : %object.2
// CHECK-NEXT:            Decl %d.5 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    UnionTypeAnnotation
// CHECK-NEXT:                        NullableTypeAnnotation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        ObjectTypeAnnotation
// CHECK-NEXT:                            ObjectTypeProperty
// CHECK-NEXT:                                Id 'b'
// CHECK-NEXT:                                GenericTypeAnnotation
// CHECK-NEXT:                                    Id 'T'
// CHECK-NEXT:                                Variance
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        FunctionDeclaration : %function.3
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 't' [D:E:%d.4 't']
// CHECK-NEXT:            BlockStatement
