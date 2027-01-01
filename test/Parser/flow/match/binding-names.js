/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: echo 'match (x) { const abc => {} 1 as de => {} {const f} => {} }' | %hermesc -parse-flow -Xparse-flow-match -dump-ast -pretty=0 -dump-source-location=range - | %FileCheck %s
// RUN: (! echo 'match (x) { const if => {} }' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CONST
// RUN: (! echo 'match (x) { 1 as if => {} }' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck %s --check-prefix=AS

// CONST: :1:19: error: 'identifier' expected in match pattern
// AS: :1:18: error: 'identifier' expected in match pattern

// This used to be the location of the next token.
// CHECK: "name":"abc","range":[18,21]
// CHECK-SAME: "name":"de","range":[33,35]
// CHECK-SAME: "key":{"type":"Identifier","name":"f","range":[49,50]
