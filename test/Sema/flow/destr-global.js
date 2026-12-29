/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -script -dump-sema -fno-std-globals %s 2>&1 | %FileCheckOrRegen --match-full-lines %s

// The variables of a pattern that are global properties have the type any, like
// `var x: number`, because untyped code can overwrite them.

'use strict';

var x: number = 1;
var [a, [b]]: [number, [string]] = [1, ['s']];
var {c, d: e = 2}: {c: ?number, d: number} = {c: 3, d: 4};
var {f} = {f: 5};
let [g]: [number] = [1];
function local(): void {
  var [h]: [number] = [1];
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}destr-global.js:15:6: warning: ft: global property type annotations are unsound and are ignored
// CHECK-NEXT:var x: number = 1;
// CHECK-NEXT:     ^~~~~~~~
// CHECK-NEXT:{{.*}}destr-global.js:16:13: warning: ft: global property type annotations are unsound and are ignored
// CHECK-NEXT:var [a, [b]]: [number, [string]] = [1, ['s']];
// CHECK-NEXT:            ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}destr-global.js:17:18: warning: ft: global property type annotations are unsound and are ignored
// CHECK-NEXT:var {c, d: e = 2}: {c: ?number, d: number} = {c: 3, d: 4};
// CHECK-NEXT:                 ^~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}destr-global.js:20:1: warning: ft: global property type annotations are unsound and are ignored
// CHECK-NEXT:function local(): void {
// CHECK-NEXT:^
// CHECK-NEXT:%tuple.1 = tuple(string)
// CHECK-NEXT:%tuple.2 = tuple(number, %tuple.1)
// CHECK-NEXT:%union.3 = union(void | null | number)
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  c: %union.3
// CHECK-NEXT:  d: number
// CHECK-NEXT:})
// CHECK-NEXT:%tuple.5 = tuple(number)
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  f: number
// CHECK-NEXT:})
// CHECK-NEXT:%function.7 = function(): void

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'x' GlobalProperty : any
// CHECK-NEXT:        Decl %d.2 'a' GlobalProperty : any
// CHECK-NEXT:        Decl %d.3 'b' GlobalProperty : any
// CHECK-NEXT:        Decl %d.4 'c' GlobalProperty : any
// CHECK-NEXT:        Decl %d.5 'e' GlobalProperty : any
// CHECK-NEXT:        Decl %d.6 'f' GlobalProperty : any
// CHECK-NEXT:        Decl %d.7 'g' Let : number
// CHECK-NEXT:        Decl %d.8 'local' GlobalProperty : any
// CHECK-NEXT:        hoistedFunction local
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.9 'h' Var : number
// CHECK-NEXT:            Decl %d.10 'arguments' Var Arguments

// CHECK:Program Scope %s.1
// CHECK-NEXT:    ExpressionStatement
// CHECK-NEXT:        StringLiteral : "use strict"
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            NumericLiteral : 1
// CHECK-NEXT:            Id 'x' [D:E:%d.1 'x']
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            ArrayExpression : %tuple.2
// CHECK-NEXT:                NumericLiteral : 1
// CHECK-NEXT:                ArrayExpression : %tuple.1
// CHECK-NEXT:                    StringLiteral : "s"
// CHECK-NEXT:            ArrayPattern : %tuple.2
// CHECK-NEXT:                Id 'a' [D:E:%d.2 'a'] : number
// CHECK-NEXT:                ArrayPattern : %tuple.1
// CHECK-NEXT:                    Id 'b' [D:E:%d.3 'b'] : string
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            ObjectExpression : %object.4
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    NumericLiteral : 3
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'd'
// CHECK-NEXT:                    NumericLiteral : 4
// CHECK-NEXT:            ObjectPattern : %object.4
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    Id 'c' [D:E:%d.4 'c'] : %union.3
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'd'
// CHECK-NEXT:                    AssignmentPattern
// CHECK-NEXT:                        Id 'e' [D:E:%d.5 'e'] : number
// CHECK-NEXT:                        NumericLiteral : 2
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            ObjectExpression : %object.6
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'f'
// CHECK-NEXT:                    NumericLiteral : 5
// CHECK-NEXT:            ObjectPattern : %object.6
// CHECK-NEXT:                Property
// CHECK-NEXT:                    Id 'f'
// CHECK-NEXT:                    Id 'f' [D:E:%d.6 'f'] : number
// CHECK-NEXT:    VariableDeclaration
// CHECK-NEXT:        VariableDeclarator
// CHECK-NEXT:            ArrayExpression : %tuple.5
// CHECK-NEXT:                NumericLiteral : 1
// CHECK-NEXT:            ArrayPattern : %tuple.5
// CHECK-NEXT:                Id 'g' [D:E:%d.7 'g'] : number
// CHECK-NEXT:    FunctionDeclaration : %function.7
// CHECK-NEXT:        Id 'local' [D:E:%d.8 'local']
// CHECK-NEXT:        BlockStatement
// CHECK-NEXT:            VariableDeclaration
// CHECK-NEXT:                VariableDeclarator
// CHECK-NEXT:                    ArrayExpression : %tuple.5
// CHECK-NEXT:                        NumericLiteral : 1
// CHECK-NEXT:                    ArrayPattern : %tuple.5
// CHECK-NEXT:                        Id 'h' [D:E:%d.9 'h'] : number
