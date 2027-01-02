/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Xasync-generators -dump-ir %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -Xasync-generators -Od -dump-bytecode %s 2>&1) | %FileCheck --match-full-lines %s

// The builtin that gets the prototype for a new async generator object uses its
// caller, so only the function made by the async generator transform can call
// it.

function notAsyncGenerator() {
  return $SHBuiltin.getAsyncGeneratorPrototype();
}
// CHECK: {{.*}}: error: getAsyncGeneratorPrototype must be called by an async generator function

// This is the inner generator.
async function* inner() {
  $SHBuiltin.getAsyncGeneratorPrototype();
}
// CHECK: {{.*}}: error: getAsyncGeneratorPrototype must be called by an async generator function
