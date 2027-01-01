/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-jsx -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: printf 'x = match (y) { 1 => 2 } / 2' | %hermesc -parse-flow -Xparse-flow-match -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=MATCH

<a/> / 1;
<a></a> / 2;
<></>
/ 3 / 4;

// CHECK: "value":1,"raw":"1"},"operator":"\/"}
// CHECK-SAME: "value":2,"raw":"2"},"operator":"\/"}
// CHECK-SAME: "value":3,"raw":"3"},"operator":"\/"}
// CHECK-SAME: "value":4,"raw":"4"},"operator":"\/"}

// MATCH: "type":"MatchExpression"
// MATCH-SAME: "value":2,"raw":"2"},"operator":"\/"}
