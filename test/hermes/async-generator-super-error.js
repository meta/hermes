/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -Xasync-generators -dump-ir %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

// A function that is not a method has no super, also not in a method.

async function* declaration() { yield super.x; }
const expression = async function* () { yield super.x; };
const object = {
  method() {
    return async function* () { yield super.x; };
  },
  property: async function* () { yield super.x; },
};

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}async-generator-super-error.js:12:39: error: super not allowed here
// CHECK-NEXT:async function* declaration() { yield super.x; }
// CHECK-NEXT:                                      ^~~~~~~
// CHECK-NEXT:{{.*}}async-generator-super-error.js:13:47: error: super not allowed here
// CHECK-NEXT:const expression = async function* () { yield super.x; };
// CHECK-NEXT:                                              ^~~~~~~
// CHECK-NEXT:{{.*}}async-generator-super-error.js:16:39: error: super not allowed here
// CHECK-NEXT:    return async function* () { yield super.x; };
// CHECK-NEXT:                                      ^~~~~~~
// CHECK-NEXT:{{.*}}async-generator-super-error.js:18:40: error: super not allowed here
// CHECK-NEXT:  property: async function* () { yield super.x; },
// CHECK-NEXT:                                       ^~~~~~~
// CHECK-NEXT:Emitted 4 errors. exiting.
