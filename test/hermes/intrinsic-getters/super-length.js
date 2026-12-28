/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines %s

// `super.length` runs the getter with the object literal as `this`, which
// is not a typed array: TypeError in both engines. Native code must not
// serve it from the typed array that `super` starts at.

var o = {
  __proto__: new Uint8Array(3),
  f() {
    return super.length;
  },
};
try {
  print(o.f());
} catch (e) {
  print(e.name + ": " + e.message);
}

// CHECK: TypeError: A TypedArray function was called on a non TypedArray
