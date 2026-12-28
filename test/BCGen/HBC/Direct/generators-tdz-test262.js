/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Under -test262, definite TDZ reads inside generators and async functions must
// compile cleanly and throw ReferenceError at runtime.
//
// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck %s

function* genTdz() {
  yield x;
  let x = 1;
}

try {
  genTdz().next();
  print("genTdz: bad");
} catch (e) {
  print("genTdz:", e.name);
}
// CHECK: genTdz: ReferenceError

let x = [1];
async function forAwaitTdz() {
  for await (let x of x) {
    return x;
  }
}

forAwaitTdz().then(
  function() { print("forAwaitTdz: bad"); },
  function(e) { print("forAwaitTdz:", e.name); }
);
// CHECK: forAwaitTdz: ReferenceError
