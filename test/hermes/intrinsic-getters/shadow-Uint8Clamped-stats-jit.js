/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug, jit
// RUN: %hermes -Xes6-block-scoping -O -Xjit=force -stats %S/shadow-Uint8Clamped.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of shadow-Uint8Clamped.js under -Xjit=force. JIT code's
// GetById misses call _sh_ljs_get_by_id_rjs, whose native hook serves the fast
// reads, so the count is that of shadow-Uint8Clamped-stats.js.
// NumGetByIdIntrinsic, the fast reads: 10 in the loop over target = 10.

// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
