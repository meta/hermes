/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=2 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=2 %s | %FileCheck --match-full-lines %s
// REQUIRES: jit
// UNSUPPORTED: debugger

// Without the debugger, a `debugger` statement does nothing. It must neither
// keep the function from being compiled nor corrupt the code around it. In a
// debugger build the JIT leaves such functions to the interpreter.
function dbg(x) {
  debugger;
  return x + 1;
}

print(dbg(41));
// CHECK: JIT successfully compiled FunctionID 1, 'dbg'
// CHECK: 42
