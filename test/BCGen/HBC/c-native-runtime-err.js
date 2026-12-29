/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -O0 -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -O -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -typed -O0 -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -typed -O -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermes -O0 %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermes -typed -O %s 2>&1) | %FileCheck --match-full-lines %s

// Bytecode cannot use the native runtime.

const runtime = $SHBuiltin.c_native_runtime();
// CHECK:{{.*}}c-native-runtime-err.js:[[@LINE-1]]:44: error: c_native_runtime is not supported in bytecode
print(runtime === runtime);

// CHECK:Emitted 1 errors in the backend. exiting.
