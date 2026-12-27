/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -typed -O0 -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -typed -O -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermes -typed -O0 %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermes -typed -O %s 2>&1) | %FileCheck --match-full-lines %s

// Bytecode cannot call native functions. The error is at the declaration, also
// if the function is not used.

const _abs = $SHBuiltin.extern_c({include: 'stdlib.h'}, function abs(x: c_int): c_int {
  throw 0;
});
// CHECK:{{.*}}extern-c-err.js:[[@LINE-3]]:14: error: extern_c is not supported in bytecode

const _unused = $SHBuiltin.extern_c({include: 'stdlib.h'}, function labs(x: c_long): c_long {
  throw 0;
});
// CHECK:{{.*}}extern-c-err.js:[[@LINE-3]]:17: error: extern_c is not supported in bytecode

print(_abs(-3));

// CHECK:Emitted 2 errors in the backend. exiting.
