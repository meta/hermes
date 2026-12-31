/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error %S/../hermes/try-get-by-id-widths.js | %FileCheck --match-full-lines %S/../hermes/try-get-by-id-widths.js
// REQUIRES: jit

// Read globals whose names have an index of 8, 16 or 32 bits.
