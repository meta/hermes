/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -typed -Xparse-component-syntax -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Typed mode doesn't support components and hooks. The declarations in them have
// no types.

hook useH() {
  let x = 1;
  function g() {
    return x;
  }
}

component C() {
  let x = 1;
  function g() {
    return x;
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}component-hook-unsupported.js:13:1: error: ft: hook declarations unsupported
// CHECK-NEXT:hook useH() {
// CHECK-NEXT:^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}component-hook-unsupported.js:20:1: error: ft: component declarations unsupported
// CHECK-NEXT:component C() {
// CHECK-NEXT:^~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 2 errors. exiting.
