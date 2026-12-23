/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %hermesc -typed -dump-sema %t.js | %FileCheck %s

// A cycle of 100,002 aliases reaches completeForwardType through the union
// alias U and the nullable types (dz 01a2832c-c807). Alias A_i is, by i % 7: an
// object field, a tuple element, a function `this`, a function parameter after
// `this`, a function return type, an object indexer value, or a nullable type.
// `x: U` parses no union annotation, so U is canonicalized only when
// completeForwardType completes it. Each alias has one edge to the next, so a
// nested kind or union arm that reachesCycle() skipped would leave the cycle
// open and A0 non-looping. A canonical union lists its non-looping arms,
// sorted, before its looping arms, and the A0 object sorts before B by field
// name, so a non-looping A0 would be listed first. B listed first shows that A0
// is a looping arm. The number of aliases is a multiple of 7, so the dumper
// collapses the cycle to 7 types.

// CHECK: %union.[[U:[0-9]+]] = union(%[[B:object.[0-9]+]] |
// CHECK-SAME: %[[A:object.[0-9]+]])
// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U]]): void
// CHECK: %[[B]] = object({
// CHECK-NEXT:   +z: number
// CHECK-NEXT: })
// CHECK: %[[A]] = object({
// CHECK-NEXT:   +next: %tuple.{{[0-9]+}}
// CHECK-NEXT: })
// CHECK: %union.{{[0-9]+}} = union(void | null | %[[A]])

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
    '?' + next,
  ];
  lines.push('type A' + i + ' = ' + kinds[i % 7] + ';');
}
lines.push('type B = {+z: number};');
lines.push('type U = A0 | B;');
lines.push('function f(x: U): void {}');
print(lines.join('\n'));
