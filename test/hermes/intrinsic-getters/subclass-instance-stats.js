/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/subclass-instance.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of subclass-instance.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the loop over u = 10.
// NumGetByIdAccessor, the interpreter's getter reads: 1 read made while the
// runtime initializes (an empty script counts 1) + 10 for x.length (a subclass
// instance) = 11.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 10 + 11 = 21 and NumGetByIdIntrinsic would not
// exist.

// STAT: 11 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
