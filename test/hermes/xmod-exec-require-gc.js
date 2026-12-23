/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -target=HBC -emit-binary -out=%t %s && %hermes -O -b %t | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Tests that the exports cached by the Metro require optimization survive a GC.

function metroRequire(id) {
  'noinline';
  return {id: id};
}

$SHBuiltin.moduleFactory(
  0,
  function (global, require) {
    function get() {
      'noinline';
      return require(1);
    }
    var before = get();
    gc();
    print(get() === before, before.id);
  })(undefined, metroRequire);
// CHECK: true 1
