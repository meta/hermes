/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// The walk of completeForwardType settles a type when its whole region ran
// without an event. Start reaches the cycle Cyc -> UC -> Cyc through Root,
// which is not on the cycle, and S is shared by Root and Cyc. Cyc and UC wait
// until the visit of Cyc, the cycle's entry, finishes; Again then reaches all
// of them again. The test pins the output of this shape.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type Root = {+s: S, +c: Cyc};
type S = {+v: number, +w: string};
type Cyc = {+s: S, +u: UC};
type UC = Cyc | null;
type Start = Root | string;
type Again = {+s: S, +c: Cyc, +u: UC} | boolean;
function f(a: Start, b: Again, c: UC): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(null | %object.6)
// CHECK-NEXT:%union.3 = union(string | %object.7)
// CHECK-NEXT:%union.4 = union(boolean | %object.8)
// CHECK-NEXT:%function.5 = function(a: %union.3, b: %union.4, c: %union.2): void
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  +s: %object.9
// CHECK-NEXT:  +u: %union.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  +s: %object.9
// CHECK-NEXT:  +c: %object.6
// CHECK-NEXT:})
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  +s: %object.9
// CHECK-NEXT:  +c: %object.6
// CHECK-NEXT:  +u: %union.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  +v: number
// CHECK-NEXT:  +w: string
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
// CHECK-NEXT:            Decl %d.4 'a' Parameter : %union.3
// CHECK-NEXT:            Decl %d.5 'b' Parameter : %union.4
// CHECK-NEXT:            Decl %d.6 'c' Parameter : %union.2
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Root'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'S'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'Cyc'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'S'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'w'
// CHECK-NEXT:                    StringTypeAnnotation
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Cyc'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'S'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'u'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'UC'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'UC'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'Cyc'
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'Root'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Again'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 's'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'S'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'c'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'Cyc'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'u'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'UC'
// CHECK-NEXT:                        Variance
// CHECK-NEXT:                BooleanTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'a' [D:E:%d.4 'a']
// CHECK-NEXT:            Id 'b' [D:E:%d.5 'b']
// CHECK-NEXT:            Id 'c' [D:E:%d.6 'c']
// CHECK-NEXT:            BlockStatement
