/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// The looping arm of each union does not stop the sorted arms from folding:
// true | false is boolean, and "a" is absorbed by string.

type L = {n: L | true | false | null};
type M = {s: M | "a" | string};
function f(l: L, m: M): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  n: %union.5
// CHECK-NEXT:})
// CHECK-NEXT:%object.3 = object({
// CHECK-NEXT:  s: %union.6
// CHECK-NEXT:})
// CHECK-NEXT:%function.4 = function(l: %object.2, m: %object.3): void
// CHECK-NEXT:%union.5 = union(null | boolean | %object.2)
// CHECK-NEXT:%union.6 = union(string | %object.3)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.4
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'l' Parameter : %object.2
// CHECK-NEXT:            Decl %d.5 'm' Parameter : %object.3
// CHECK-NEXT:            Decl %d.6 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'n'
// CHECK-NEXT:                    UnionTypeAnnotation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'L'
// CHECK-NEXT:                        BooleanLiteralTypeAnnotation
// CHECK-NEXT:                        BooleanLiteralTypeAnnotation
// CHECK-NEXT:                        NullLiteralTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'M'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                    UnionTypeAnnotation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'M'
// CHECK-NEXT:                        StringLiteralTypeAnnotation
// CHECK-NEXT:                        StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.4
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'l' [D:E:%d.4 'l']
// CHECK-NEXT:            Id 'm' [D:E:%d.5 'm']
// CHECK-NEXT:            BlockStatement
