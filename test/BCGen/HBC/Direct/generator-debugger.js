/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb -Od %s < %s.debug | %FileCheck %s
// REQUIRES: debugger, direct_bcgen

function* gen(a) {
  let b = a + 1;
  yield 1;
  yield b + 10;
}

debugger;
var it = gen(5);
print("r1:", it.next().value);
print("r2:", it.next().value);

// CHECK: Break on 'debugger' statement in global
// CHECK: Set breakpoint 1
// CHECK: Break on breakpoint 1 in gen
// CHECK: 5
// CHECK: 6
// CHECK: r1: 1
// CHECK: r2: 16
