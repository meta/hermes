/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s

// The error in a function that is compiled lazily is an exception.

function f() {
  // Functions in it, before and after the error.
  const before = () => 1;
  const runtime = $SHBuiltin.c_native_runtime();
  const after = () => 2;
  return [before, runtime, after];
}
for (let i = 0; i < 2; ++i) {
  try {
    f();
  } catch (e) {
    print(e.name, e.message);
  }
}
// CHECK: SyntaxError 15:46:c_native_runtime is not supported in bytecode
// CHECK-NEXT: SyntaxError 15:46:c_native_runtime is not supported in bytecode

// Other functions can still be compiled.
function g() { return (() => 'g')(); }
print(g());
// CHECK-NEXT: g
