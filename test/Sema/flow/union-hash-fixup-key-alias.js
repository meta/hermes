/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s | %FileCheckOrRegen %s --match-full-lines

// Section 7's program with both specializations made before the fixup: K
// specializes Box<U> while U holds [A] looping (one sorted arm), and K2
// specializes Box<U2>, U2 completed after G<U> is expanded (two sorted
// arms), so Box files two records under different hashes. The fixup sorts
// U's [A] in place, which changes U's hash: K's earlier record moves into
// K2's bucket, after K2's record, and the two keys are now equal. Every
// later lookup, the re-lookup loop's for K and K2 and g's, must find K's
// record, the earliest: the dump shows which class each use gets. Pins:
// SpecializationTable::find returning the first equal record of the
// bucket instead of the earliest, skipping the move of a record, or
// leaving U out of FlowChecker's reverse index (each makes the lookups
// find K2's record, and the uses get K2's class); keeping U's cached hash
// across setCanonicalTypes ("cannot assign class K to class K2").

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type U2 = [A] | string; type G<T> = number;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
type K = Box<U>; type K2 = Box<U2>;
function f(k: K): void { const c: K2 = k; }
function g(b: Box<[number] | string>): K2 { return b; }

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(string | %tuple.11)
// CHECK-NEXT:%class.3 = class(Box {
// CHECK-NEXT:  %constructor: %function.7
// CHECK-NEXT:  %homeObject: %class.12
// CHECK-NEXT:  v: %union.2
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.4 = class_constructor(%class.3)
// CHECK-NEXT:%class.5 = class(Box {
// CHECK-NEXT:  %constructor: %function.8
// CHECK-NEXT:  %homeObject: %class.13
// CHECK-NEXT:  v: %union.2
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.6 = class_constructor(%class.5)
// CHECK-NEXT:%function.7 = function(this: %class.3, v: %union.2): void
// CHECK-NEXT:%function.8 = function(this: %class.5, v: %union.2): void
// CHECK-NEXT:%function.9 = function(k: %class.3): void
// CHECK-NEXT:%function.10 = function(b: %class.3): %class.3
// CHECK-NEXT:%tuple.11 = tuple(number)
// CHECK-NEXT:%class.12 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.13 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'Box' Class
// CHECK-NEXT:        Decl %d.3 'f' Var : %function.9
// CHECK-NEXT:        Decl %d.4 'g' Var : %function.10
// CHECK-NEXT:        Decl %d.5 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.6 'Box' Class : %class_constructor.4
// CHECK-NEXT:        Decl %d.7 'Box' Class : %class_constructor.6
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        hoistedFunction g
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.8 'v' Parameter
// CHECK-NEXT:            Decl %d.9 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.10 'k' Parameter : %class.3
// CHECK-NEXT:            Decl %d.11 'c' Const : %class.3
// CHECK-NEXT:            Decl %d.12 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:            Decl %d.13 'b' Parameter : %class.3
// CHECK-NEXT:            Decl %d.14 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.15 'v' Parameter : %union.2
// CHECK-NEXT:            Decl %d.16 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.17 'v' Parameter : %union.2
// CHECK-NEXT:            Decl %d.18 'arguments' Var Arguments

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
// CHECK-NEXT:            Id 'U2'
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
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'Box' [D:E:%d.6 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.2
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.7
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.7
// CHECK-NEXT:                        Id 'v' [D:E:%d.15 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.2
// CHECK-NEXT:                                    MemberExpression : %union.2
// CHECK-NEXT:                                        ThisExpression : %class.3
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.15 'v'] : %union.2
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'Box' [D:E:%d.7 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.2
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.8
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.8
// CHECK-NEXT:                        Id 'v' [D:E:%d.17 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.2
// CHECK-NEXT:                                    MemberExpression : %union.2
// CHECK-NEXT:                                        ThisExpression : %class.5
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.17 'v'] : %union.2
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
// CHECK-NEXT:                        Id 'v' [D:E:%d.8 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.8 'v']
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'Box'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K2'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'Box'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'U2'
// CHECK-NEXT:        FunctionDeclaration : %function.9
// CHECK-NEXT:            Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:            Id 'k' [D:E:%d.10 'k']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'k' [D:E:%d.10 'k'] : %class.3
// CHECK-NEXT:                        Id 'c' [D:E:%d.11 'c']
// CHECK-NEXT:        FunctionDeclaration : %function.10
// CHECK-NEXT:            Id 'g' [D:E:%d.4 'g']
// CHECK-NEXT:            Id 'b' [D:E:%d.13 'b']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    Id 'b' [D:E:%d.13 'b'] : %class.3
