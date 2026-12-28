/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug, jit
// RUN: %hermes -Xes6-block-scoping -O -Xjit=force -stats %S/values.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of values.js under -Xjit=force. JIT code's GetById misses
// call _sh_ljs_get_by_id_rjs, whose native hook serves the fast reads, so the
// count is that of values-stats.js.
// NumGetByIdIntrinsic, the fast reads: 12 kinds x 4 views x 3 names = 144 +
// ArrayBuffer: 2 + DataView: 3 views x 2 names = 6 + Map: 3 + Set: 3 = 158.

// STAT: 158 vm - NumGetByIdIntrinsic: {{.*}}
