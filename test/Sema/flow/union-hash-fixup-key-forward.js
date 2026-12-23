/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// The forward union U | number in BW is canonicalized, and Box<U | number>
// is keyed by it, while U still holds [A] looping: two sorted arms and one
// looping. The fixup then rewrites it in place to three sorted arms, which
// changes its hash, and Box<U2 | number> must find that specialization.
// Pins: UnionType::setCanonicalTypes keeping the cached hash ("cannot
// assign class BW to class Box<...>"). Skipping the move of the record
// does not fail it: the fixup's re-lookup loop then misses and files the
// same specialization again under the new hash.

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type G<T> = number;
type U2 = [A] | string;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
type BW = Box<U | number>;
function f(b: BW): void { const c: Box<U2 | number> = b; }

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class.2 = class(Box {
// CHECK-NEXT:  %constructor: %function.5
// CHECK-NEXT:  %homeObject: %class.7
// CHECK-NEXT:  v: %union.3
// CHECK-NEXT:})
// CHECK-NEXT:%union.3 = union(string | number | %tuple.8)
// CHECK-NEXT:%class_constructor.4 = class_constructor(%class.2)
// CHECK-NEXT:%function.5 = function(this: %class.2, v: %union.3): void
// CHECK-NEXT:%function.6 = function(b: %class.2): void
// CHECK-NEXT:%class.7 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.8 = tuple(number)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'Box' Class
// CHECK-NEXT:        Decl %d.3 'f' Var : %function.6
// CHECK-NEXT:        Decl %d.4 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.5 'Box' Class : %class_constructor.4
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:            Decl %d.6 'v' Parameter
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.8 'b' Parameter : %class.2
// CHECK-NEXT:            Decl %d.9 'c' Const : %class.2
// CHECK-NEXT:            Decl %d.10 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.11 'v' Parameter : %union.3
// CHECK-NEXT:            Decl %d.12 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'R'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:                BooleanTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'G'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'G'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U2'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                TupleTypeAnnotation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'Box' [D:E:%d.5 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.3
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.5
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.5
// CHECK-NEXT:                        Id 'v' [D:E:%d.11 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.3
// CHECK-NEXT:                                    MemberExpression : %union.3
// CHECK-NEXT:                                        ThisExpression : %class.2
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.11 'v'] : %union.3
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression
// CHECK-NEXT:                        Id 'v' [D:E:%d.6 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.6 'v']
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'BW'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'Box'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    UnionTypeAnnotation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'U'
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.6
// CHECK-NEXT:            Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:            Id 'b' [D:E:%d.8 'b']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'b' [D:E:%d.8 'b'] : %class.2
// CHECK-NEXT:                        Id 'c' [D:E:%d.9 'c']
