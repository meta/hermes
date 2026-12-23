/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// When U is completed, its arm [A] reaches the unexpanded G<U>, so U keeps
// [A] looping, and E.value's union keeps [U] looping, since it reaches U's
// looping arm. The fixup sweep classifies E.value's union again before U,
// so [U] still reaches that looping arm and stays looping: a conservative
// partition, never compared. Then U's [A], settled to [number], is sorted,
// and U has no looping arm. The dump prints sorted arms first, and objects
// sort after tuples: U prints its tuple first, E.value's union prints
// {e: number} first and its looping [U] last. This also pins the second
// clause of TypeInfo::reachesCycle (reaching a union with a looping arm):
// without it, E.value's union sorts [U].

type R = [A] | {r: number};
type E = {value: [U] | {e: number}};
type U = [A] | {u: number};
type A = G<U>;
type G<T> = number;

function f(r: R, e: E, u: U, a: A): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(%tuple.6 | %object.7)
// CHECK-NEXT:%object.3 = object({
// CHECK-NEXT:  value: %union.8
// CHECK-NEXT:})
// CHECK-NEXT:%union.4 = union(%tuple.6 | %object.9)
// CHECK-NEXT:%function.5 = function(r: %union.2, e: %object.3, u: %union.4, a: number): void
// CHECK-NEXT:%tuple.6 = tuple(number)
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  r: number
// CHECK-NEXT:})
// CHECK-NEXT:%union.8 = union(%object.10 | %tuple.11)
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  u: number
// CHECK-NEXT:})
// CHECK-NEXT:%object.10 = object({
// CHECK-NEXT:  e: number
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.11 = tuple(%union.4)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.5
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'r' Parameter : %union.2
// CHECK-NEXT:            Decl %d.5 'e' Parameter : %object.3
// CHECK-NEXT:            Decl %d.6 'u' Parameter : %union.4
// CHECK-NEXT:            Decl %d.7 'a' Parameter : number
// CHECK-NEXT:            Decl %d.8 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'R'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'r'
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'E'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'value'
// CHECK-NEXT:                    UnionTypeAnnotation
// CHECK-NEXT:                        TupleTypeAnnotation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'U'
// CHECK-NEXT:                        ObjectTypeAnnotation
// CHECK-NEXT:                            ObjectTypeProperty
// CHECK-NEXT:                                Id 'e'
// CHECK-NEXT:                                NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'u'
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'G'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'G'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            NumberTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'r' [D:E:%d.4 'r']
// CHECK-NEXT:            Id 'e' [D:E:%d.5 'e']
// CHECK-NEXT:            Id 'u' [D:E:%d.6 'u']
// CHECK-NEXT:            Id 'a' [D:E:%d.7 'a']
// CHECK-NEXT:            BlockStatement
