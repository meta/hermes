/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xasync-generators -commonjs -dump-bytecode %s 2>&1 | %FileCheck %s

// The names that the transform adds to a strict function are not declared, but
// the user can't do anything about that.
async function* g() {
  'use strict';
  yield 1;
}

// CHECK-NOT: warning:
// CHECK: Bytecode File Information
