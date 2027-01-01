/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-jsx -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: (! %python -c "print('<a b=' * 100000)" | %hermesc -parse-jsx -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NESTED

// NESTED: error: Too many nested expressions/statements/declarations

// The value of an attribute can be an element or a fragment.
<a b=<c></c> d-e=<><f/>text</> g=<h/>/>;
<i j=<k/>>/</i>;
// After it, the outer element goes on like before.
<l><m n=<o/>/>more text</l>;
<p q=<r/>/>/2/1;

// CHECK: {"type":"JSXAttribute","name":{"type":"JSXIdentifier","name":"b"},"value":{"type":"JSXElement"
// CHECK-SAME: {"type":"JSXAttribute","name":{"type":"JSXIdentifier","name":"d-e"},"value":{"type":"JSXFragment"
// CHECK-SAME: {"type":"JSXText","value":"text","raw":"text"}
// CHECK-SAME: {"type":"JSXAttribute","name":{"type":"JSXIdentifier","name":"g"},"value":{"type":"JSXElement"
// CHECK-SAME: "selfClosing":true}
// CHECK-SAME: {"type":"JSXAttribute","name":{"type":"JSXIdentifier","name":"j"},"value":{"type":"JSXElement"
// CHECK-SAME: {"type":"JSXText","value":"\/","raw":"\/"}
// CHECK-SAME: {"type":"JSXText","value":"more text","raw":"more text"}
// CHECK-SAME: "type":"BinaryExpression","left":{"type":"BinaryExpression","left":{"type":"JSXElement"
