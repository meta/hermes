/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %shermes --typed --dump-sema -fno-std-globals %t.js | %FileCheck %s --match-full-lines

// A compile smoke test of a chain of 3,000 aliases U<i> = {a: U<i-1>} |
// null, each a union whose object arm reaches no cycle. Classifying each
// arm queries TypeInfo::reachesCycle along the chain. The dump does not
// show the partition (null sorts first either way). The cache that keeps
// such a chain linear is exercised at 100,000 levels by
// FlowLoweringTest.DeepUnionChain, whose unionOf queries every level.

// CHECK: %untyped_function.1 = untyped_function()
// CHECK-NEXT: %union.2 = union(null | %object.4)
// CHECK-NEXT: %function.3 = function(y: %union.2): void
// CHECK-NEXT: %object.4 = object({
// CHECK-NEXT:   a: %union.5
// CHECK-NEXT: })
// CHECK: %union.6001 = union(null | %object.6002)
// CHECK-NEXT: %object.6002 = object({
// CHECK-NEXT:   a: null
// CHECK-NEXT: })
// CHECK-EMPTY:
// CHECK: Decl %d.{{[0-9]+}} 'y' Parameter : %union.2

var n = 3000;
var lines = ['type U0 = null;'];
for (var i = 1; i <= n; ++i)
  lines.push('type U' + i + ' = {a: U' + (i - 1) + '} | null;');
lines.push('function g(y: U' + n + '): void {}');
print(lines.join('\n'));
