/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %hermesc -Werror -typed -dump-sema %t.js | %FileCheck %s

// U is a union of 101 instantiations G<0> ... G<100>. Each one misses the
// specialization cache and expands G once, one after another in the same
// resolver. The expansion depth must come back after each expansion,
// otherwise the 101st exceeds the limit of 100 nested expansions and
// reports "too deeply nested generic type alias expansion".

// The union line has exactly 101 object arms: the first, 99 intervening ones,
// then the last. The repeated arm is wrapped in an outer group so that the
// regex does not end in `}}}`, which FileCheck cannot parse.
// CHECK: %union.[[U:[0-9]+]] = union(%[[FIRST:object.[0-9]+]] | {{((%object\.[0-9]+ \| ){99})}}%[[LAST:object.[0-9]+]])
// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U]]): void
// CHECK: %[[FIRST]] = object({
// CHECK-NEXT:   +v: 0
// CHECK-NEXT: })
// CHECK: %[[LAST]] = object({
// CHECK-NEXT:   +v: 100
// CHECK-NEXT: })

var n = 101;
var arms = [];
for (var i = 0; i < n; ++i)
  arms.push('G<' + i + '>');
print('type G<T> = {+v: T};');
print('type U = ' + arms.join(' | ') + ';');
print('function f(x: U): void {}');
