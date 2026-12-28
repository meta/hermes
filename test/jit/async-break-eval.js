/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -w -emit-async-break-check -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=2 %s | %FileCheck --match-full-lines %s
// REQUIRES: jit
// A debugger build leaves functions with AsyncBreakCheck to the interpreter,
// and all code compiled by eval has it there.
// UNSUPPORTED: debugger

// Functions with AsyncBreakCheck are compiled, also those that eval creates.
// In that code the instruction comes from -emit-async-break-check too.

print("start");
// CHECK: JIT successfully compiled FunctionID 0, 'global'
// CHECK: start

print(eval("(function sum(n) { var s = 0; while (n) s += n--; return s; })(4)"));
// CHECK: JIT successfully compiled FunctionID 0, 'eval'
// CHECK: JIT successfully compiled FunctionID 1, 'sum'
// CHECK: 10
