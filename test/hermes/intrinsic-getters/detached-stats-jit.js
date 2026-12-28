/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug, jit
// RUN: %hermes -Xes6-block-scoping -O -Xhermes-internal-test-methods -Xjit=force -stats %S/detached.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of detached.js under -Xjit=force. JIT code's GetById misses
// call _sh_ljs_get_by_id_rjs, whose native hook serves the fast reads, so the
// count is that of detached-stats.js.
// NumGetByIdIntrinsic, the fast reads: 6 before the detach + 4 after it (typed
// array and ArrayBuffer) = 10.

// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
