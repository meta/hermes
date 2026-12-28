/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug, jit
// RUN: %hermes -Xes6-block-scoping -O -Xjit=force -stats %S/length-getter-swapped.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of length-getter-swapped.js under -Xjit=force. JIT code's
// GetById misses call _sh_ljs_get_by_id_rjs, whose native hook serves the fast
// reads, so the count is that of length-getter-swapped-stats.js.
// NumGetByIdIntrinsic, the fast reads: the 10 warmed reads in the first loop;
// none after the swap.

// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
