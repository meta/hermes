/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-flow-match -dump-ast -pretty=0 %s | %FileCheck %s

// The parser reads these types twice, first as the return type of an arrow
// function, which can't be a function type with unnamed parameters.
((x): infer A extends (T, U) => string);
// CHECK: {"type":"TypeCastExpression","expression":{"type":"Identifier","name":"x"},"typeAnnotation":{"type":"TypeAnnotation","typeAnnotation":{"type":"InferTypeAnnotation"
((x: any): infer A extends (T, U) => void);
// CHECK-SAME: {"type":"TypeCastExpression","expression":{"type":"TypeCastExpression"

// Here it is the other way around.
a ? (b) : ((x): infer A extends T => c ? d : e);
// CHECK-SAME: "alternate":{"type":"ArrowFunctionExpression"
