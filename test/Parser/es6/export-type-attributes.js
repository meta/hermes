/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: %hermesc -parse-ts -dump-ast -pretty=0 %s | %FileCheck %s

export type * from "a" with {b: "c"};
// CHECK: {"type":"ExportAllDeclaration","source":{"type":"StringLiteral","value":"a"},"attributes":[{"type":"ImportAttribute","key":{"type":"Identifier","name":"b"},"value":{"type":"StringLiteral","value":"c"}}],"exportKind":"type"}
export type {d} from "e" with {f: "g"};
// CHECK-SAME: "source":{"type":"StringLiteral","value":"e"},"attributes":[{"type":"ImportAttribute","key":{"type":"Identifier","name":"f"},"value":{"type":"StringLiteral","value":"g"}}],"exportKind":"type"}
