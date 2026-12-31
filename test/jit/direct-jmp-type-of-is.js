/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -Xjit=force -Xjit-crash-on-error %S/../BCGen/HBC/jmp-type-of-is.js | %FileCheck --match-full-lines %S/../BCGen/HBC/jmp-type-of-is.js
// RUN: %hermes -Od -Xjit=force -Xdump-jitcode=2 %S/../BCGen/HBC/jmp-type-of-is.js | %FileCheck %s
// REQUIRES: jit, direct_bcgen

// Both forms of JmpTypeOfIs in the JIT, in the bytecode from DirectBCGen.

// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'nearBackward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'farBackward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'nearForward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'farForward'
