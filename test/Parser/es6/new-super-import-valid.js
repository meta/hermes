/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty-json %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -parse-flow -dump-ast -pretty-json %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheck --match-full-lines %s

// `new import.meta()` / `new import.meta`, `new (import('a'))()`,
// `new super.C()` / `new super.C`, `new super['C']()`, and `new (super())()`
// are all syntactically valid.

new import.meta();
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "MetaProperty",

new import.meta;
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "MetaProperty",

new (import('a'))();
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "ImportExpression",

class C extends Base {
  constructor() {
    new (super())();
  }
  static make() {
    new super.C();
    new super.C;
    new super['C']();
  }
}
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "CallExpression",
// CHECK-NEXT:   "callee": {
// CHECK-NEXT:     "type": "Super"
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "MemberExpression",
// CHECK-NEXT:   "object": {
// CHECK-NEXT:     "type": "Super"
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "MemberExpression",
// CHECK-NEXT:   "object": {
// CHECK-NEXT:     "type": "Super"
// CHECK: "type": "NewExpression",
// CHECK-NEXT: "callee": {
// CHECK-NEXT:   "type": "MemberExpression",
// CHECK-NEXT:   "object": {
// CHECK-NEXT:     "type": "Super"
