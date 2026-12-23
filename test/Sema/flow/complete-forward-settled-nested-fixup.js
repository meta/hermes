/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheckOrRegen --match-full-lines %s

// Specializing Sub<D> resolves its superclass Box<Touch<D>> through a nested
// resolver, whose fixup reclassifies the arms of D, a union of the outer
// scope: D collapses to [number] (see union-fixup-reclassifies.js).
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

class Box<T> {
  v: T;
  constructor(v: T) {
    this.v = v;
  }
}
type Touch<X> = Box<X>;
class Sub<T> extends Box<Touch<T>> {}
type B<T> = number;
type C<T> = [B<D>];
type D = [B<D>] | C<number>;
type S = Sub<D>;
type K = {+s: S, +d: D};
type Start = K | string;
function f(s: S, k: K, st: Start, e: [number]): number {
  var d: D = e;
  return d[0];
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%tuple.2 = tuple(number)
// CHECK-NEXT:%class.3 = class(Sub extends %class.10 {
// CHECK-NEXT:  %homeObject: %class.14
// CHECK-NEXT:})
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  +s: %class.3
// CHECK-NEXT:  +d: %tuple.2
// CHECK-NEXT:})
// CHECK-NEXT:%union.5 = union(string | %object.4)
// CHECK-NEXT:%class_constructor.6 = class_constructor(%class.3)
// CHECK-NEXT:%class.7 = class(Box {
// CHECK-NEXT:  %constructor: %function.9
// CHECK-NEXT:  %homeObject: %class.15
// CHECK-NEXT:  v: %tuple.2
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.8 = class_constructor(%class.7)
// CHECK-NEXT:%function.9 = function(this: %class.7, v: %tuple.2): void
// CHECK-NEXT:%class.10 = class(Box {
// CHECK-NEXT:  %constructor: %function.12
// CHECK-NEXT:  %homeObject: %class.16
// CHECK-NEXT:  v: %class.7
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.11 = class_constructor(%class.10)
// CHECK-NEXT:%function.12 = function(this: %class.10, v: %class.7): void
// CHECK-NEXT:%function.13 = function(s: %class.3, k: %object.4, st: %union.5, e: %tuple.2): number
// CHECK-NEXT:%class.14 = class( extends %class.16 {
// CHECK-NEXT:})
// CHECK-NEXT:%class.15 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.16 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'Box' Class
// CHECK-NEXT:        Decl %d.3 'Sub' Class
// CHECK-NEXT:        Decl %d.4 'f' Var : %function.13
// CHECK-NEXT:        Decl %d.5 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.6 'Sub' Class : %class_constructor.6
// CHECK-NEXT:        Decl %d.7 'Box' Class : %class_constructor.8
// CHECK-NEXT:        Decl %d.8 'Box' Class : %class_constructor.11
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:            Decl %d.9 'v' Parameter
// CHECK-NEXT:            Decl %d.10 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.11 's' Parameter : %class.3
// CHECK-NEXT:            Decl %d.12 'k' Parameter : %object.4
// CHECK-NEXT:            Decl %d.13 'st' Parameter : %union.5
// CHECK-NEXT:            Decl %d.14 'e' Parameter : %tuple.2
// CHECK-NEXT:            Decl %d.15 'd' Var : %tuple.2
// CHECK-NEXT:            Decl %d.16 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11
// CHECK-NEXT:            Decl %d.17 'v' Parameter : %tuple.2
// CHECK-NEXT:            Decl %d.18 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.12
// CHECK-NEXT:            Decl %d.19 'v' Parameter : %class.7
// CHECK-NEXT:            Decl %d.20 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'Box' [D:E:%d.7 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %tuple.2
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.9
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.9
// CHECK-NEXT:                        Id 'v' [D:E:%d.17 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %tuple.2
// CHECK-NEXT:                                    MemberExpression : %tuple.2
// CHECK-NEXT:                                        ThisExpression : %class.7
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.17 'v'] : %tuple.2
// CHECK-NEXT:        ClassDeclaration Scope %s.6
// CHECK-NEXT:            Id 'Box' [D:E:%d.8 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %class.7
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.12
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.12
// CHECK-NEXT:                        Id 'v' [D:E:%d.19 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %class.7
// CHECK-NEXT:                                    MemberExpression : %class.7
// CHECK-NEXT:                                        ThisExpression : %class.10
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.19 'v'] : %class.7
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
// CHECK-NEXT:                        Id 'v' [D:E:%d.9 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.9 'v']
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Touch'
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'Box'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'X'
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'Sub' [D:E:%d.6 'Sub']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            Id 'Box' [D:E:%d.8 'Box'] : %class_constructor.11
// CHECK-NEXT:            TypeParameterInstantiation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'Touch'
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'T'
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'Sub' [D:E:%d.3 'Sub']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:            TypeParameterInstantiation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'Touch'
// CHECK-NEXT:                    TypeParameterInstantiation
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'T'
// CHECK-NEXT:            ClassBody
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
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'S'
// CHECK-NEXT:            GenericTypeAnnotation
// CHECK-NEXT:                Id 'Sub'
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'D'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'K'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'S'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'd'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'D'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'Start'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'K'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.13
// CHECK-NEXT:            Id 'f' [D:E:%d.4 'f']
// CHECK-NEXT:            Id 's' [D:E:%d.11 's']
// CHECK-NEXT:            Id 'k' [D:E:%d.12 'k']
// CHECK-NEXT:            Id 'st' [D:E:%d.13 'st']
// CHECK-NEXT:            Id 'e' [D:E:%d.14 'e']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'e' [D:E:%d.14 'e'] : %tuple.2
// CHECK-NEXT:                        Id 'd' [D:E:%d.15 'd']
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    MemberExpression : number
// CHECK-NEXT:                        Id 'd' [D:E:%d.15 'd'] : %tuple.2
// CHECK-NEXT:                        NumericLiteral : 0
