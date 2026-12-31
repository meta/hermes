/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline -Xjit=force -Xjit-crash-on-error %S/../BCGen/HBC/jmp-type-of-is.js | %FileCheck --match-full-lines %S/../BCGen/HBC/jmp-type-of-is.js
// RUN: %hermes -O -fno-inline -Xjit=force -Xdump-jitcode=2 %S/../BCGen/HBC/jmp-type-of-is.js | %FileCheck %s
// REQUIRES: jit

// Both forms of JmpTypeOfIs in the JIT, forward and backward.

// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'nearBackward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'farBackward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'nearForward'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'farForward'
