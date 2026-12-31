/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'x as A<B> >= y' | %hermesc -parse-ts -dump-ast -pretty=0 -dump-source-location=range - | %FileCheck %s

// The token after the type is scanned twice. That doesn't change where the cast
// ends.
// CHECK: "type":"BinaryExpression","left":{"type":"TSAsExpression"
// CHECK-SAME: "range":[0,9]},"right":{"type":"Identifier","name":"y","range":[13,14]},"operator":">=","range":[0,14]}
