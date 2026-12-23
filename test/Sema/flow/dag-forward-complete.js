/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js && %hermesc -typed -dump-sema %t.js | %FileCheck --match-full-lines %s

// The dag-alias program of dz 01a28b21-2fde at n = 200: A_i = {+a:
// A_(i+1), +b: A_(i+1)} for i < 200, A200 = number, and U = A0 | string.
// Level k is reached by 2^k paths. completeForwardType settles each level
// once its walk is over, so the shared levels are walked once; a walk that
// visits a type once per path does not finish (2^200 visits), so a
// regression shows up as a hang: lit has no per-test time limit. The checks
// follow the output of the compiler before completed types were settled at
// n = 5 and n = 16, which has this shape at every n.

// CHECK: %union.2 = union(string | %object.4)
// CHECK-NEXT: %function.3 = function(x: %union.2): void
// CHECK-NEXT: %object.4 = object({
// CHECK-NEXT:   +a: %object.5
// CHECK-NEXT:   +b: %object.5
// CHECK-NEXT: })
// CHECK: %object.202 = object({
// CHECK-NEXT:   +a: %object.203
// CHECK-NEXT:   +b: %object.203
// CHECK-NEXT: })
// CHECK-NEXT: %object.203 = object({
// CHECK-NEXT:   +a: number
// CHECK-NEXT:   +b: number
// CHECK-NEXT: })
// CHECK-EMPTY:
// CHECK: Decl %d.{{[0-9]+}} 'x' Parameter : %union.2

var n = 200;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push(
    'type A' + i + ' = {+a: A' + (i + 1) + ', +b: A' + (i + 1) + '};',
  );
lines.push('type A' + n + ' = number;');
lines.push('type U = A0 | string;');
lines.push('function f(x: U): void {}');
print(lines.join('\n'));
