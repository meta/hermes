/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// An unannotated parameter typed from the expected function type also takes
// its optional flag; in the body it has the optional parameter's type,
// `number | void`.

function run(cb: (x?: number) => void): void {
  cb();
}
run(x => {});

const f: (x: number, y?: string) => void = (x, y) => {};

// Required in the expected type: stays required.
const g: (x: number) => void = x => {};

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%function.2 = function(x: number, y?: string): void
// CHECK-NEXT:%function.3 = function(x: number): void
// CHECK-NEXT:%function.4 = function(x?: number): void
// CHECK-NEXT:%function.5 = function(cb: %function.4): void
// CHECK-NEXT:%union.6 = union(void | number)
// CHECK-NEXT:%union.7 = union(void | string)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'run' Var : %function.5
// CHECK-NEXT:        Decl %d.3 'f' Const : %function.2
// CHECK-NEXT:        Decl %d.4 'g' Const : %function.3
// CHECK-NEXT:        Decl %d.5 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction run
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.6 'cb' Parameter : %function.4
// CHECK-NEXT:            Decl %d.7 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:            Decl %d.8 'x' Parameter : %union.6
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:            Decl %d.9 'x' Parameter : number
// CHECK-NEXT:            Decl %d.10 'y' Parameter : %union.7
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:            Decl %d.11 'x' Parameter : number

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        FunctionDeclaration : %function.5
// CHECK-NEXT:            Id 'run' [D:E:%d.2 'run']
// CHECK-NEXT:            Id 'cb' [D:E:%d.6 'cb']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    CallExpression : void
// CHECK-NEXT:                        Id 'cb' [D:E:%d.6 'cb'] : %function.4
// CHECK-NEXT:        ExpressionStatement
// CHECK-NEXT:            CallExpression : void
// CHECK-NEXT:                Id 'run' [D:E:%d.2 'run'] : %function.5
// CHECK-NEXT:                ArrowFunctionExpression : %function.4
// CHECK-NEXT:                    Id 'x' [D:E:%d.8 'x']
// CHECK-NEXT:                    BlockStatement
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ArrowFunctionExpression : %function.2
// CHECK-NEXT:                    Id 'x' [D:E:%d.9 'x']
// CHECK-NEXT:                    Id 'y' [D:E:%d.10 'y']
// CHECK-NEXT:                    BlockStatement
// CHECK-NEXT:                Id 'f' [D:E:%d.3 'f']
// CHECK-NEXT:        VariableDeclaration
// CHECK-NEXT:            VariableDeclarator
// CHECK-NEXT:                ArrowFunctionExpression : %function.3
// CHECK-NEXT:                    Id 'x' [D:E:%d.11 'x']
// CHECK-NEXT:                    BlockStatement
// CHECK-NEXT:                Id 'g' [D:E:%d.4 'g']
