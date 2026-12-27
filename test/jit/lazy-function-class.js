/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Run the lazy function class test under the JIT, which compiles the
// CreateClosure (for every function kind), CreateBaseClass and
// CreateDerivedClass instructions that create its functions.
// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error %S/../hermes/lazy-function-class.js | %FileCheck --match-full-lines %S/../hermes/lazy-function-class.js
// RUN: %hermes -lazy -Xjit=force -Xjit-crash-on-error %S/../hermes/lazy-function-class.js | %FileCheck --match-full-lines %S/../hermes/lazy-function-class.js
// REQUIRES: jit
