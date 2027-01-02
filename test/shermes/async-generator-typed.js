/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -verify-ir -Xasync-generators -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O0 -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// Async generators work in typed code.
'use strict';

async function* f(a: number) {
  yield a;
}
let g = f;
g = async function* (a: number) {
  yield a + 1;
};
f(1).next().then((r) => print(r.value));
g(1).next().then((r) => print(r.value));
// CHECK: 1
// CHECK-NEXT: 2
