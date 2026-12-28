/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb -Od %s < %s.debug | %FileCheck %s
// REQUIRES: debugger, direct_bcgen

async function test(v) {
  var doubled = v * 2;
  print('inside async:', doubled);
}

debugger;

test(21).then(() => {
  print('done');
});

// CHECK: Break on 'debugger' statement in global
// CHECK: Set breakpoint 1
// CHECK: Break on breakpoint 1 in ?anon_0_test
// CHECK: 42
// CHECK: inside async: 42
// CHECK: Stepped to global
