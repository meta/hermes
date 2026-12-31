/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %S/../BCGen/HBC/Direct/large-table-indices.js > %t.js
// RUN: %hermes -Od -eager -Xjit=force -Xjit-crash-on-error %t.js 2>/dev/null | %FileCheck --match-full-lines %S/../BCGen/HBC/Direct/large-table-indices.js
// REQUIRES: jit, direct_bcgen

// Instructions with an index of more than 16 bits in the JIT.
