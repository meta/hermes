/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -Xhermes-internal-test-methods -stats %S/detached.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of detached.js.
// NumGetByIdIntrinsic, the fast reads: 6 before the detach + 4 after it (typed
// array and ArrayBuffer) = 10.
// NumGetByIdAccessor, the interpreter's getter reads: 2 for the DataView reads
// after the detach (they throw) = 2.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 10 + 2 = 12 and NumGetByIdIntrinsic would not
// exist.

// STAT: 2 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
