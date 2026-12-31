/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -Xjit=force -Xjit-crash-on-error %S/../BCGen/HBC/extended-opcodes.js | %FileCheck --match-full-lines %S/../BCGen/HBC/extended-opcodes.js
// RUN: %hermes -Od -Xjit=force -Xdump-jitcode=2 %S/../BCGen/HBC/extended-opcodes.js | %FileCheck %s
// REQUIRES: jit, direct_bcgen

// Every instruction in the second level of opcodes, with DirectBCGen, in the
// JIT.

// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'global'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'defineOwnByIndex'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'getterSetter'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'del'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'directEval'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'bigint'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'reifyLoose'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'reifyStrict'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'generator'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'asyncFunction'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'manyParams'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'classes'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'byVal'
// CHECK-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'put'
