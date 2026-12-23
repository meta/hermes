/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// When D is completed, its arm [B<D>] reaches the unexpanded B<D>, so it is
// looping, and C<number> is [number], so it is sorted. Both settle to
// [number]. The fixup classifies all of D's arms again, so both are sorted
// then, merge, and D collapses to [number]: d is a tuple and can be
// indexed.

type B<T> = number;
type C<T> = [B<D>];
type D = [B<D>] | C<number>;

function f(e: [number]): number {
  var d: D = e;
  return d[0];
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%tuple.2 = tuple(number)
// CHECK-NEXT:%function.3 = function(e: %tuple.2): number

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.3
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'e' Parameter : %tuple.2
// CHECK-NEXT:            Decl %d.5 'd' Var : %tuple.2
// CHECK-NEXT:            Decl %d.6 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'B'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'C'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            TupleTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'B'
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'D'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'D'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'B'
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'D'
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'C'
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.3
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'e' [D:E:%d.4 'e']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'e' [D:E:%d.4 'e'] : %tuple.2
// CHECK-NEXT:                        Id 'd' [D:E:%d.5 'd']
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    MemberExpression : number
// CHECK-NEXT:                        Id 'd' [D:E:%d.5 'd'] : %tuple.2
// CHECK-NEXT:                        NumericLiteral : 0
