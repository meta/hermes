/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: sed -e 's/^var N = 1000;$/var N = 0;/' %s > %t.zero.js
// RUN: %hermes -O -print-stats %t.zero.js > %t.zero.out 2>&1
// RUN: %hermes -O -print-stats %s > %t.n.out 2>&1
// RUN: %FileCheck --check-prefix=STATS %s < %t.zero.out
// RUN: %FileCheck --check-prefix=STATS %s < %t.n.out
// RUN: awk '/NumHCObjectParentChanges/ {print $1}' %t.zero.out > %t.zero.txt
// RUN: awk '/NumHCObjectParentChanges/ {print $1}' %t.n.out > %t.n.txt
// RUN: diff %t.zero.txt %t.n.txt
// STATS: NumHCObjectParentChanges

// Creating a function whose parent is Function.prototype,
// %GeneratorFunction.prototype% or %AsyncFunction.prototype% must not enter
// HiddenClass::updateObjectParentSlowPath, which counts
// NumHCObjectParentChanges. The same source runs with N = 0 and N = 1000 and
// the two counts must be equal; one slow-path call per created function
// would add 5 * N.
// The functions are stored so the optimizer keeps their creation, and none of
// their properties are read: materializing a generator or async function
// takes the slow path. No derived class is created: its parent is the
// superclass.

var N = 1000;
var sink = new Array(5 * N);
var k = 0;
for (var i = 0; i < N; ++i) {
  sink[k++] = function () {};
  sink[k++] = () => {};
  sink[k++] = function* () {};
  sink[k++] = async function () {};
  sink[k++] = class {};
}
print(sink.length);
