/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/freeze-seal.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of freeze-seal.js.
// NumGetByIdIntrinsic, the fast reads: 3 calls of readAll() x 8 reads = 24.
// NumGetByIdAccessor, the interpreter's getter reads: none, so the statistic is
// not printed.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 24 and NumGetByIdIntrinsic would not exist.

// STAT-NOT: {{.*}}NumGetByIdAccessor{{.*}}
// STAT: 24 vm - NumGetByIdIntrinsic: {{.*}}
