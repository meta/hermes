/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// U1 and U2 share one raw UnionType, canonicalized by whichever of them
// finishes first, and both are reached from the shared object N.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type U1 = U2;
type U2 = {+v: number} | string;
type N = {+a: U1, +b: U2};
type Start = {+n: N, +m: N} | null;
type Other = {+u: U1, +n: N} | boolean;
function f(s: Start, o: Other, a: U1, b: U2): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(string | %object.6)
// CHECK-NEXT:%union.3 = union(null | %object.7)
// CHECK-NEXT:%union.4 = union(boolean | %object.8)
// CHECK-NEXT:%function.5 = function(s: %union.3, o: %union.4, a: %union.2, b: %union.2): void
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  +v: number
// CHECK-NEXT:})
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  +n: %object.9
// CHECK-NEXT:  +m: %object.9
// CHECK-NEXT:})
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  +u: %union.2
// CHECK-NEXT:  +n: %object.9
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  +a: %union.2
// CHECK-NEXT:  +b: %union.2
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.5
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 's' Parameter : %union.3
// CHECK-NEXT:            Decl %d.5 'o' Parameter : %union.4
// CHECK-NEXT:            Decl %d.6 'a' Parameter : %union.2
// CHECK-NEXT:            Decl %d.7 'b' Parameter : %union.2
// CHECK-NEXT:            Decl %d.8 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U1'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'U2'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U2'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'v'
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'N'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U1'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U2'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'n'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'N'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'm'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'N'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Other'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'u'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'U1'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'n'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'N'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                BooleanTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.4 's']
// CHECK-NEXT:            Id 'o' [D:E:%d.5 'o']
// CHECK-NEXT:            Id 'a' [D:E:%d.6 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.7 'b']
// CHECK-NEXT:            BlockStatement
