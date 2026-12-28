/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/shadow-Uint8Clamped.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of shadow-Uint8Clamped.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the loop over target = 10.
// NumGetByIdAccessor, the interpreter's getter reads: 12 for all[i].length
// after the mutation, group invalid + 2 for target.length and target.byteLength
// = 14.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 10 + 14 = 24 and NumGetByIdIntrinsic would not
// exist.

// STAT: 14 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
