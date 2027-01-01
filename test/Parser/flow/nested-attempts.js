/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-flow-match -dump-ast -pretty=0 %s | %FileCheck %s

// The parser can't know whether `extends B` belongs to `infer A`, and whether
// `match(x)` starts a statement, before it has parsed it. If not, it goes back.
// Nested ones must not take exponential time.

type T =
infer A extends [infer A extends [infer A extends [infer A extends [
infer A extends [infer A extends [infer A extends [infer A extends [
infer A extends [infer A extends [infer A extends [infer A extends [
infer A extends [infer A extends [infer A extends [infer A extends [
infer A extends [infer A extends [infer A extends [infer A extends [
infer A extends [infer A extends [infer A extends [infer A extends [
x
] ? C : D] ? C : D] ? C : D] ? C : D
] ? C : D] ? C : D] ? C : D] ? C : D
] ? C : D] ? C : D] ? C : D] ? C : D
] ? C : D] ? C : D] ? C : D] ? C : D
] ? C : D] ? C : D] ? C : D] ? C : D
] ? C : D] ? C : D] ? C : D] ? C : D
;

match(() => { match(() => { match(() => { match(() => {
match(() => { match(() => { match(() => { match(() => {
match(() => { match(() => { match(() => { match(() => {
match(() => { match(() => { match(() => { match(() => {
match(() => { match(() => { match(() => { match(() => {
match(() => { match(() => { match(() => { match(() => {
x;
}); }); }); });
}); }); }); });
}); }); }); });
}); }); }); });
}); }); }); });
}); }); }); });

// CHECK: "type":"ConditionalTypeAnnotation"
// CHECK-SAME: "callee":{"type":"Identifier","name":"match"}
