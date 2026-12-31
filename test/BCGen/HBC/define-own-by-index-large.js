/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline -target=HBC -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -O -fno-inline %s | %FileCheck --match-full-lines %s

// Check that large indices are not truncated or treated as negative.
// Direct/define-own-by-index-large.js, and define-own-by-index-large.js and
// direct-define-own-by-index-large.js in test/jit use this file too.

function f(x, y, z) {
  return {300: x, 70000: y, 3000000000: z};
}
// CHKBC-LABEL: Function<f>(
// CHKBC: DefineOwnByIndex {{.*}}, 300
// CHKBC: DefineOwnByIndex {{.*}}, 70000
// CHKBC: DefineOwnByIndex {{.*}}, 3000000000

print(JSON.stringify(f(1, 2, 3)));
// CHECK: {"300":1,"70000":2,"3000000000":3}
