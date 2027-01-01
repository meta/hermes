/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty=0 %s | %FileCheck %s

// The slash is a division, and not the start of a regular expression.
function f() { return new.target / 2 / 1; }
// CHECK: {"type":"BinaryExpression","left":{"type":"BinaryExpression","left":{"type":"MetaProperty"

function g() {
  new.target
  /2/g;
}
// CHECK-SAME: {"type":"BinaryExpression","left":{"type":"BinaryExpression","left":{"type":"MetaProperty"
