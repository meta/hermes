/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty=0 %s | %FileCheck %s

// Only the class is strict.
declare class A {
  static x: number;
}
static;
declare export class B {}
interface;
declare class C {}
010;
declare class D {}
/r/g;

// CHECK: {"type":"DeclareClass"
// CHECK-SAME: {"type":"ExpressionStatement","expression":{"type":"Identifier","name":"static"}
// CHECK-SAME: {"type":"ExpressionStatement","expression":{"type":"Identifier","name":"interface"}
// CHECK-SAME: {"type":"ExpressionStatement","expression":{"type":"NumericLiteral","value":8
// CHECK-SAME: {"type":"ExpressionStatement","expression":{"type":"RegExpLiteral","pattern":"r"
