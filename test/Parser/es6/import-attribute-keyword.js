/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty=0 %s | %FileCheck %s

// RUN: (! printf 'import a from "a" with {default: "b", "default": "c"};' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DUPLICATE

// DUPLICATE: :1:39: error: duplicate key in import attributes

// RUN: printf 'import a from "a"\nwith {type: "b"}' | %hermesc -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=NEWLINE

// NEWLINE: {"type":"ImportAttribute","key":{"type":"Identifier","name":"type"}

// The key of an attribute can be any name.
import a from "a" with {default: "b", static: "c", if: "d"};
// CHECK: {"type":"ImportAttribute","key":{"type":"Identifier","name":"default"},"value":{"type":"StringLiteral","value":"b"}}
// CHECK-SAME: {"type":"ImportAttribute","key":{"type":"Identifier","name":"static"},"value":{"type":"StringLiteral","value":"c"}}
// CHECK-SAME: {"type":"ImportAttribute","key":{"type":"Identifier","name":"if"},"value":{"type":"StringLiteral","value":"d"}}
