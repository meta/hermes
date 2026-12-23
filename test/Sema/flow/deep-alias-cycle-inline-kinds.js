/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %hermesc -typed -dump-sema %t.js | %FileCheck %s

// A cycle of 100,002 aliases is classified as an arm of the inline union of
// f's parameter (dz 01a2832c-c807). Alias A_i is, by i % 6:
// an object field, a tuple element, a function `this`, a function
// parameter after `this`, a function return type, or an object indexer
// value. Each alias has one edge to the next, so a kind of part that
// reachesCycle() skipped would leave the cycle open and A0 non-looping,
// sorted before B. B listed first shows that A0 is a looping arm. The number
// of aliases is a multiple of 6, so the dumper collapses the cycle to 6 types.

// CHECK: %union.[[U:[0-9]+]] = union(%[[B:object.[0-9]+]] |
// CHECK-SAME: %[[A:object.[0-9]+]])
// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U]]): void
// CHECK: %[[B]] = object({
// CHECK-NEXT:   +z: number
// CHECK-NEXT: })
// CHECK: %[[A]] = object({
// CHECK-NEXT:   +next: %tuple.{{[0-9]+}}
// CHECK-NEXT: })

var n = 100002;
var lines = [];
for (var i = 0; i < n; ++i) {
  var next = 'A' + ((i + 1) % n);
  var kinds = [
    '{+next: ' + next + '}',
    '[' + next + ', number]',
    '(this: ' + next + ') => void',
    '(this: number, x: ' + next + ') => void',
    '() => ' + next,
    '{+[k: string]: ' + next + '}',
  ];
  lines.push('type A' + i + ' = ' + kinds[i % 6] + ';');
}
lines.push('type B = {+z: number};');
lines.push('function f(x: A0 | B): void {}');
print(lines.join('\n'));
