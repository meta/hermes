/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Werror -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: printf 'type F = (n\\u0075mber: T) => T;' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=FLOW

// A reserved word with escapes can be the name of a property.
x.\u0069f;
({\u0069f: 1, get \u{66}or() {}});
class A { #\u0069f; };
// Without escapes, this is only a reserved word in strict mode.
st\u0061tic;

// CHECK: "property":{"type":"Identifier","name":"if"}
// CHECK-SAME: "key":{"type":"Identifier","name":"if"}
// CHECK-SAME: "key":{"type":"Identifier","name":"for"}
// CHECK-SAME: {"type":"ClassPrivateProperty","key":{"type":"Identifier","name":"if"}
// CHECK-SAME: "expression":{"type":"Identifier","name":"static"}

// The name of a parameter isn't the name of a type.
// FLOW: {"type":"FunctionTypeParam","name":{"type":"Identifier","name":"number"}
