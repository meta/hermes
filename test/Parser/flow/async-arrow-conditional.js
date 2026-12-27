/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty-json %s | %FileCheck --match-full-lines %s

// Conditional expressions where the consequent is an `async(...)` call and the
// alternate is an arrow function must not misparse `: c =>` as a Flow return
// type annotation, while generic and explicitly typed async arrows with
// parenthesized concise bodies must preserve their typeParameters/returnType.

1 ? async(a.b) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "CallExpression",

0 ? async(a) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "CallExpression",

1 ? async (a) => (b) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "async": true

1 ? async (a: number): number => a : 3;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "NumericLiteral",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "returnType": {
// CHECK-NEXT:       "type": "TypeAnnotation",
// CHECK:     "async": true

1 ? async<T>(x: T) => (x) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "typeParameters": {
// CHECK-NEXT:       "type": "TypeParameterDeclaration",
// CHECK:     "async": true

1 ? async<T: U>(x: T) => (x) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "typeParameters": {
// CHECK-NEXT:       "type": "TypeParameterDeclaration",
// CHECK:     "async": true

1 ? async (x): number => (x) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "returnType": {
// CHECK-NEXT:       "type": "TypeAnnotation",
// CHECK:     "async": true

1 ? async (x): Foo[] => (x) : c => 2;
// CHECK: "type": "ConditionalExpression",
// CHECK:   "alternate": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:   "consequent": {
// CHECK-NEXT:     "type": "ArrowFunctionExpression",
// CHECK:     "returnType": {
// CHECK-NEXT:       "type": "TypeAnnotation",
// CHECK:     "async": true
