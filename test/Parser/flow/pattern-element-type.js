/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty=0 %s | %FileCheck %s

// Unlike in TypeScript, the elements of a pattern can have types.
let [a: T, {k: b: T}] = x;
// CHECK: "name":"a","typeAnnotation":{"type":"TypeAnnotation"
// CHECK-SAME: "name":"b","typeAnnotation":{"type":"TypeAnnotation"

([c: T]) => 1;
// CHECK-SAME: "name":"c","typeAnnotation":{"type":"TypeAnnotation"

({k: d: T}) => 1;
// CHECK-SAME: "name":"d","typeAnnotation":{"type":"TypeAnnotation"
