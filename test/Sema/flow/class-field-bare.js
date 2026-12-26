/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheckOrRegen --match-full-lines %s

// A field with neither a type annotation nor an initializer has type 'any'.

class A {
  x;
  static s;
  #p;
  static #q;
}

// Declares the inherited field again.
class B extends A {
  x;
}

class G<T> {
  v: T;
  x;
  static s;
  #p;
}
new G<number>();

const C: any = class {
  x;
};

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%class_constructor.2 = class_constructor(%class.7)
// CHECK-NEXT:%class_constructor.3 = class_constructor(%class.8)
// CHECK-NEXT:%class.4 = class(G {
// CHECK-NEXT:  %homeObject: %class.9
// CHECK-NEXT:  %staticObject: %class.10
// CHECK-NEXT:  v: number
// CHECK-NEXT:  x: any
// CHECK-NEXT:  #p: any
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.5 = class_constructor(%class.4)
// CHECK-NEXT:%class_constructor.6 = class_constructor(%class.11)
// CHECK-NEXT:%class.7 = class(A {
// CHECK-NEXT:  %homeObject: %class.12
// CHECK-NEXT:  %staticObject: %class.13
// CHECK-NEXT:  x: any
// CHECK-NEXT:  #p: any
// CHECK-NEXT:})
// CHECK-NEXT:%class.8 = class(B extends %class.7 {
// CHECK-NEXT:  %homeObject: %class.14
// CHECK-NEXT:  %staticObject: %class.15
// CHECK-NEXT:  x: any
// CHECK-NEXT:})
// CHECK-NEXT:%class.9 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.10 = class( {
// CHECK-NEXT:  s: any
// CHECK-NEXT:})
// CHECK-NEXT:%class.11 = class( {
// CHECK-NEXT:  %homeObject: %class.16
// CHECK-NEXT:  x: any
// CHECK-NEXT:})
// CHECK-NEXT:%class.12 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.13 = class( {
// CHECK-NEXT:  s: any
// CHECK-NEXT:  #q: any
// CHECK-NEXT:})
// CHECK-NEXT:%class.14 = class( extends %class.12 {
// CHECK-NEXT:})
// CHECK-NEXT:%class.15 = class( extends %class.13 {
// CHECK-NEXT:})
// CHECK-NEXT:%class.16 = class( {
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'A' Class : %class_constructor.2
// CHECK-NEXT:        Decl %d.3 'B' Class : %class_constructor.3
// CHECK-NEXT:        Decl %d.4 'G' Class
// CHECK-NEXT:        Decl %d.5 'C' Const : any
// CHECK-NEXT:        Decl %d.6 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.7 'G' Class : %class_constructor.5
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.8 '#p' PrivateField
// CHECK-NEXT:            Decl %d.9 '#q' PrivateField
// CHECK-NEXT:            Decl %d.10 's' Const
// CHECK-NEXT:            Decl %d.11 'q' Const
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:            Decl %d.12 '#p' PrivateField
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:            Decl %d.13 '#p' PrivateField
// CHECK-NEXT:            Decl %d.14 's' Const
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'A' [D:E:%d.2 'A']
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : any
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                ClassProperty : any
// CHECK-NEXT:                    Id 's' [D:E:%d.10 's']
// CHECK-NEXT:                ClassPrivateProperty : any
// CHECK-NEXT:                    Id 'p' [D:E:%d.8 '#p']
// CHECK-NEXT:                ClassPrivateProperty : any
// CHECK-NEXT:                    Id 'q' [D:%d.9 E:%d.11 'q']
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'B' [D:E:%d.3 'B']
// CHECK-NEXT:            Id 'A' [D:E:%d.2 'A'] : %class_constructor.2
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : any
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:        ClassDeclaration Scope %s.6
// CHECK-NEXT:            Id 'G' [D:E:%d.7 'G']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : number
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                ClassProperty : any
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                ClassProperty : any
// CHECK-NEXT:                    Id 's' [D:E:%d.14 's']
// CHECK-NEXT:                ClassPrivateProperty : any
// CHECK-NEXT:                    Id 'p' [D:E:%d.13 '#p']
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'G' [D:E:%d.4 'G']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 's'
// CHECK-NEXT:                ClassPrivateProperty
// CHECK-NEXT:                    Id 'p' [D:E:%d.12 '#p']
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            NewExpression : %class.4
// CHECK-NEXT:                Id 'G' [D:E:%d.7 'G'] : %class_constructor.5
// CHECK-NEXT:                TypeParameterInstantiation
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ClassExpression : %class_constructor.6 Scope %s.5
// CHECK-NEXT:                    ClassBody
// CHECK-NEXT:                        ClassProperty : any
// CHECK-NEXT:                            Id 'x'
// CHECK-NEXT:                Id 'C' [D:E:%d.5 'C']
