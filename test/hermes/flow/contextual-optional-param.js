/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// An unannotated callback parameter takes the expected parameter's optional
// flag, so `cb()` reaches it as `undefined`.

'use strict';

function run(cb: (x?: number) => void): void {
  cb();
  cb(1);
}

run(x => {
  print(typeof x, x);
});
// CHECK: undefined undefined
// CHECK-NEXT: number 1
