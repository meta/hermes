/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/delete-size.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of delete-size.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the loop + 1 for s.size (Set group
// still valid) = 11.
// NumGetByIdAccessor, the interpreter's getter reads: 1 read made while the
// runtime initializes (an empty script counts 1) + 0 for m.size (finds nothing)
// = 1.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 11 + 1 = 12 and NumGetByIdIntrinsic would not
// exist.

// STAT: 1 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 11 vm - NumGetByIdIntrinsic: {{.*}}
