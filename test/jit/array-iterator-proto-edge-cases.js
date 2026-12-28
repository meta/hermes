/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error %S/../hermes/array-iterator-proto-edge-cases.js | %FileCheck --match-full-lines %S/../hermes/array-iterator-proto-edge-cases.js
// RUN: %hermes -Od -Xjit=force -Xjit-crash-on-error %S/../hermes/array-iterator-proto-edge-cases.js | %FileCheck --match-full-lines %S/../hermes/array-iterator-proto-edge-cases.js
// RUN: (! %hermes -O -Xjit=force -Xjit-crash-on-error %S/../hermes/array-iterator-uncatchable-return.js 2>&1 ) | %FileCheck %S/../hermes/array-iterator-uncatchable-return.js
// REQUIRES: jit, direct_bcgen

// Run the tests of test/hermes/array-iterator-*.js in the JIT.
