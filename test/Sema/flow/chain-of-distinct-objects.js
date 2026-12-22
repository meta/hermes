/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js && %hermesc -typed -dump-sema %t.js | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O0 -emit-binary -out %t.hbc %t.js

// A compile smoke test of the chain of dz 01a28b21-3303, C_i = {+next:
// C_(i+1)} for i < 3000 and C3000 = number, whose levels are distinct
// objects of one shape. The type dumper and the lowering of the signature
// of g key types by TypeInfo::equals. Under a hash that reads only a type's
// own node, every level falls in one bucket and each insertion compares it
// with the levels before it, down the chains: cubic time, about 50 minutes
// in Release at this size (1.79 s for -dump-sema at n = 250). lit enforces
// no time limit. The dumper's map gives the numbers checked below. The IR
// of equal types is checked by FlowLoweringTest
// (RecursiveDedupIsOrderIndependent), the work bound by FlowTypeHashTest
// (ChainInsertsWithoutEquals).

// CHECK: %untyped_function.1 = untyped_function()
// CHECK-NEXT: %object.2 = object({
// CHECK-NEXT:   +next: %object.4
// CHECK-NEXT: })
// CHECK-NEXT: %function.3 = function(y: %object.2): void
// CHECK-NEXT: %object.4 = object({
// CHECK-NEXT:   +next: %object.5
// CHECK-NEXT: })
// CHECK: %object.3001 = object({
// CHECK-NEXT:   +next: %object.3002
// CHECK-NEXT: })
// CHECK-NEXT: %object.3002 = object({
// CHECK-NEXT:   +next: number
// CHECK-NEXT: })
// CHECK-EMPTY:
// CHECK: Decl %d.{{[0-9]+}} 'y' Parameter : %object.2

var n = 3000;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push('type C' + i + ' = {+next: C' + (i + 1) + '};');
lines.push('type C' + n + ' = number;');
lines.push('function g(y: C0): void {}');
print(lines.join('\n'));
