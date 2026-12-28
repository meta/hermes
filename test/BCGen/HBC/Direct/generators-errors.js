/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Without -test262, definite TDZ reads inside generator and async bodies must
// produce compile-time TDZ diagnostics (matching IRGen).
//
// RUN: (! %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s > %t.err 2>&1) && %FileCheck %s < %t.err

function* genTdz() {
  yield x;
  let x = 1;
}
// CHECK: error: TDZ violation: reading from uninitialized variable 'x'

let outerX = [1];
async function forAwaitTdz() {
  for await (let outerX of outerX) {
    return outerX;
  }
}
// CHECK: error: TDZ violation: reading from uninitialized variable 'outerX'
