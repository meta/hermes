/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/values.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of values.js.
// NumGetByIdIntrinsic, the fast reads: 12 kinds x 4 views x 3 names = 144 +
// ArrayBuffer: 2 + DataView: 3 views x 2 names = 6 + Map: 3 + Set: 3 = 158.
// NumGetByIdAccessor, the interpreter's getter reads: 1 read made while the
// runtime initializes (an empty script counts 1) = 1.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 158 + 1 = 159 and NumGetByIdIntrinsic would not
// exist.

// STAT: 1 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 158 vm - NumGetByIdIntrinsic: {{.*}}
