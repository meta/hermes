/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/dict-flags.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of dict-flags.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the first loop + 10 in the loop
// after the flag update = 20.
// NumGetByIdAccessor, the interpreter's getter reads: none, so the statistic is
// not printed.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 20 and NumGetByIdIntrinsic would not exist.

// STAT-NOT: {{.*}}NumGetByIdAccessor{{.*}}
// STAT: 20 vm - NumGetByIdIntrinsic: {{.*}}
