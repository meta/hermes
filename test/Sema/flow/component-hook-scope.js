/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-component-syntax -Xcompile=false -dump-sema %s | %FileCheckOrRegen %s --match-full-lines

// Components and hooks have the scopes of a function: a `var` belongs to them,
// not to the outer function, and their body is not a nested scope.

let x, y;

hook useH(p) {
  var x;
  {
    var y;
  }
  function g() {}
  var g;
}

component C(p: number) {
  var x;
  {
    var y;
  }
  function g() {}
  var g;
}

// The default value puts the parameters in their own scope.
component D(p: number = 1) {
  var p;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:SemContext
// CHECK-NEXT:Func loose mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'x' Let
// CHECK-NEXT:        Decl %d.2 'y' Let
// CHECK-NEXT:    Func loose mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.3 'p' Parameter
// CHECK-NEXT:            Decl %d.4 'x' Var
// CHECK-NEXT:            Decl %d.5 'y' Var
// CHECK-NEXT:            Decl %d.6 'g' Var
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments
// CHECK-NEXT:            hoistedFunction g
// CHECK-NEXT:            Scope %s.3
// CHECK-NEXT:        Func loose mayReachImplicitReturn
// CHECK-NEXT:            Scope %s.4
// CHECK-NEXT:                Decl %d.8 'arguments' Var Arguments
// CHECK-NEXT:    Func loose mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.9 'p' Parameter
// CHECK-NEXT:            Decl %d.10 'x' Var
// CHECK-NEXT:            Decl %d.11 'y' Var
// CHECK-NEXT:            Decl %d.12 'g' Var
// CHECK-NEXT:            Decl %d.13 'arguments' Var Arguments
// CHECK-NEXT:            hoistedFunction g
// CHECK-NEXT:            Scope %s.6
// CHECK-NEXT:        Func loose mayReachImplicitReturn
// CHECK-NEXT:            Scope %s.7
// CHECK-NEXT:                Decl %d.14 'arguments' Var Arguments
// CHECK-NEXT:    Func loose mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.15 'p' Parameter
// CHECK-NEXT:            Decl %d.16 'arguments' Var Arguments
// CHECK-NEXT:            Scope %s.9
// CHECK-NEXT:            Scope %s.10
// CHECK-NEXT:                Decl %d.17 'p' Var

// CHECK:Program Scope %s.1
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            Id 'x' [D:E:%d.1 'x']
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            Id 'y' [D:E:%d.2 'y']
// CHECK-NEXT:    HookDeclaration
// CHECK-NEXT:        Id 'useH'
// CHECK-NEXT:        Id 'p' [D:E:%d.3 'p']
// CHECK-NEXT:        BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    Id 'x' [D:E:%d.4 'x']
// CHECK-NEXT:            BlockStatement Scope %s.3
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'y' [D:E:%d.5 'y']
// CHECK-NEXT:            FunctionDeclaration
// CHECK-NEXT:                Id 'g' [D:E:%d.6 'g']
// CHECK-NEXT:                BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    Id 'g' [D:E:%d.6 'g']
// CHECK-NEXT:    ComponentDeclaration
// CHECK-NEXT:        Id 'C'
// CHECK-NEXT:        ComponentParameter
// CHECK-NEXT:            Id 'p'
// CHECK-NEXT:            Id 'p' [D:E:%d.9 'p']
// CHECK-NEXT:        BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    Id 'x' [D:E:%d.10 'x']
// CHECK-NEXT:            BlockStatement Scope %s.6
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        Id 'y' [D:E:%d.11 'y']
// CHECK-NEXT:            FunctionDeclaration
// CHECK-NEXT:                Id 'g' [D:E:%d.12 'g']
// CHECK-NEXT:                BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    Id 'g' [D:E:%d.12 'g']
// CHECK-NEXT:    ComponentDeclaration
// CHECK-NEXT:        Id 'D'
// CHECK-NEXT:        ComponentParameter
// CHECK-NEXT:            Id 'p'
// CHECK-NEXT:            AssignmentPattern
// CHECK-NEXT:                Id 'p' [D:E:%d.15 'p']
// CHECK-NEXT:                NumericLiteral
// CHECK-NEXT:        BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    Id 'p' [D:E:%d.17 'p']
