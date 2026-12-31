/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-generators.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-generators.js
// RUN: %hermes -typed -script -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-global-patterns.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-global-patterns.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-late-variables.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-late-variables.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-literal-types.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-literal-types.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-operators.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-operators.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-overflow.js | %FileCheck --match-full-lines --check-prefix=WRAP %S/../hermes/flow/integer-overflow.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-pointer-union.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-pointer-union.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-type-alias.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-type-alias.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-types.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-types.js
// RUN: %hermes -typed -O -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-types.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-types.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-unions.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-unions.js
// RUN: %hermes -typed -O -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/integer-unions.js | %FileCheck --match-full-lines %S/../hermes/flow/integer-unions.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../hermes/flow/array-out-of-range.js | %FileCheck --match-full-lines %S/../hermes/flow/array-out-of-range.js
// RUN: %hermes -typed -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-asserts -Xjit-emit-type-asserts %S/../shermes/flow/integer-try.js | %FileCheck --match-full-lines %S/../shermes/flow/integer-try.js
// REQUIRES: jit

// Runs the tests of the types i32 and u32 in the JIT. With -O, all of them
// compute with raw integers. The files check their results.
