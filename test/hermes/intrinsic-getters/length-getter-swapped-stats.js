/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %S/length-getter-swapped.js 2>&1 | %FileCheck --match-full-lines --check-prefix=STAT %s

// Counts the reads of length-getter-swapped.js.
// NumGetByIdIntrinsic, the fast reads: the 10 warmed reads in the first loop;
// none after the swap.
// NumGetByIdAccessor, the interpreter's getter reads: 1 read made while the
// runtime initializes (an empty script counts 1) + 1 for the printed u.length
// + 10 in the second loop (byteLength's getter) = 12.
// Without the fast path every getter read is an accessor read:
// NumGetByIdAccessor would be 12 + 10 = 22 and NumGetByIdIntrinsic would not
// exist.

// STAT: 12 vm - NumGetByIdAccessor: Number of property 'read by id' accessors
// STAT: 10 vm - NumGetByIdIntrinsic: {{.*}}
