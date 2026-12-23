/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %hermesc -typed -dump-sema %t.js | %FileCheck %s

// A cycle of 100,000 aliases A_i = {+next: A_(i+1)} reaches
// completeForwardType through the union alias U (dz 01a2832c-c807). A walk
// that recurses once per alias overflows the C++ stack here. `x: U` parses
// no union annotation, so U is canonicalized only when completeForwardType
// completes it, and reachesCycle() walks the whole cycle to classify A0. B
// sorts after A0 by field name, so B listed first shows that A0 is a looping
// arm. The dumper collapses the cycle to one type.

// CHECK: %union.[[U:[0-9]+]] = union(%[[B:object.[0-9]+]] |
// CHECK-SAME: %[[A:object.[0-9]+]])
// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U]]): %union.[[U]]
// CHECK: %[[B]] = object({
// CHECK-NEXT:   +z: number
// CHECK-NEXT: })
// CHECK: %[[A]] = object({
// CHECK-NEXT:   +next: %[[A]]
// CHECK-NEXT: })

var n = 100000;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push('type A' + i + ' = {+next: A' + ((i + 1) % n) + '};');
lines.push('type B = {+z: number};');
lines.push('type U = A0 | B;');
lines.push('function f(x: U): U { return x; }');
print(lines.join('\n'));
