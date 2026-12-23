/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js && %hermesc -typed -dump-sema %t.js | %FileCheckOrRegen --match-full-lines %s

// The DAG of dag-forward-complete.js at n = 12 whose last level points back
// to the first: A_i = {+a: A_(i+1), +b: A_(i+1)} for i < 12, A12 = {+back:
// A0}, and U = A0 | string. Every level is on the cycle, so no level settles
// before the walk of A0 is over, and each level is still walked once per
// path. The expected output is that of the compiler before completed types
// were settled; it was generated with that compiler when this test was
// written.

var n = 12;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push(
    'type A' + i + ' = {+a: A' + (i + 1) + ', +b: A' + (i + 1) + '};',
  );
lines.push('type A' + n + ' = {+back: A0};');
lines.push('type U = A0 | string;');
lines.push('function f(x: U): void {}');
print(lines.join('\n'));

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%union.2 = union(string | %object.4)
// CHECK-NEXT:%function.3 = function(x: %union.2): void
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  +a: %object.5
// CHECK-NEXT:  +b: %object.5
// CHECK-NEXT:})
// CHECK-NEXT:%object.5 = object({
// CHECK-NEXT:  +a: %object.6
// CHECK-NEXT:  +b: %object.6
// CHECK-NEXT:})
// CHECK-NEXT:%object.6 = object({
// CHECK-NEXT:  +a: %object.7
// CHECK-NEXT:  +b: %object.7
// CHECK-NEXT:})
// CHECK-NEXT:%object.7 = object({
// CHECK-NEXT:  +a: %object.8
// CHECK-NEXT:  +b: %object.8
// CHECK-NEXT:})
// CHECK-NEXT:%object.8 = object({
// CHECK-NEXT:  +a: %object.9
// CHECK-NEXT:  +b: %object.9
// CHECK-NEXT:})
// CHECK-NEXT:%object.9 = object({
// CHECK-NEXT:  +a: %object.10
// CHECK-NEXT:  +b: %object.10
// CHECK-NEXT:})
// CHECK-NEXT:%object.10 = object({
// CHECK-NEXT:  +a: %object.11
// CHECK-NEXT:  +b: %object.11
// CHECK-NEXT:})
// CHECK-NEXT:%object.11 = object({
// CHECK-NEXT:  +a: %object.12
// CHECK-NEXT:  +b: %object.12
// CHECK-NEXT:})
// CHECK-NEXT:%object.12 = object({
// CHECK-NEXT:  +a: %object.13
// CHECK-NEXT:  +b: %object.13
// CHECK-NEXT:})
// CHECK-NEXT:%object.13 = object({
// CHECK-NEXT:  +a: %object.14
// CHECK-NEXT:  +b: %object.14
// CHECK-NEXT:})
// CHECK-NEXT:%object.14 = object({
// CHECK-NEXT:  +a: %object.15
// CHECK-NEXT:  +b: %object.15
// CHECK-NEXT:})
// CHECK-NEXT:%object.15 = object({
// CHECK-NEXT:  +a: %object.16
// CHECK-NEXT:  +b: %object.16
// CHECK-NEXT:})
// CHECK-NEXT:%object.16 = object({
// CHECK-NEXT:  +back: %object.4
// CHECK-NEXT:})

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'f' Var : %function.3
// CHECK-NEXT:        Decl %d.3 'arguments' Var Arguments
// CHECK-NEXT:        hoistedFunction f
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:            Decl %d.4 'x' Parameter : %union.2
// CHECK-NEXT:            Decl %d.5 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A0'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A1'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A1'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A1'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A2'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A2'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A2'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A3'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A3'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A3'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A4'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A4'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A4'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A5'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A5'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A5'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A6'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A6'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A6'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A7'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A7'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A7'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A8'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A8'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A8'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A9'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A9'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A9'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A10'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A10'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A10'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A11'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A11'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A11'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A12'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A12'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'A12'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'back'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'A0'
// CHECK-NEXT:                    Variance
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                GenericTypeAnnotation
// CHECK-NEXT:                    Id 'A0'
// CHECK-NEXT:                StringTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.3
// CHECK-NEXT:            Id 'f' [D:E:%d.2 'f']
// CHECK-NEXT:            Id 'x' [D:E:%d.4 'x']
// CHECK-NEXT:            BlockStatement
