/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -Xjit=force -Xjit-crash-on-error %S/../BCGen/HBC/define-own-by-index-large.js | %FileCheck --match-full-lines %S/../BCGen/HBC/define-own-by-index-large.js
// REQUIRES: jit, direct_bcgen

// DefineOwnByIndex with large indices, with DirectBCGen, in the JIT.
