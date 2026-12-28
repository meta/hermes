/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/redefine-in-place.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of redefine-in-place.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the loop = 10.
// NumGetByIdAccessor, the interpreter's getter reads: 4 after the redefinition,
// group invalid: u.length, i16.length, u.byteLength, i16.byteOffset = 4.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 10 + 4 = 14 and NumGetByIdIntrinsic would not
// exist.

// STAT: 4 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
