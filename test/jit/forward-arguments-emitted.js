/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit

// What CallBuiltin emits: a call to _jit_forward_arguments for
// HermesBuiltin.applyArguments, with and without new.target, and a call to
// _jit_call_builtin for every other builtin. Only comments are checked, which
// are the same on every backend. Functions are compiled in the order of
// their first call.

function target(a) {
  return a;
}
function wrap() {
  return target.apply(this, arguments);
}
class Base {
  constructor(a) {
    this.a = a;
  }
}
class Derived extends Base {}
function spread(o) {
  return {...o};
}
print(wrap(1), new Derived(2).a, spread({x: 3}).x);

// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'wrap'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.applyArguments, 3
// CHECK-NOT: // call _jit_call_builtin
// CHECK: // call _jit_forward_arguments
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'Derived'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.applyArguments, 4
// CHECK-NOT: // call _jit_call_builtin
// CHECK: // call _jit_forward_arguments
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'spread'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.copyDataProperties, 3
// CHECK-NOT: // call _jit_forward_arguments
// CHECK: // call _jit_call_builtin
// CHECK: 1 2 3
