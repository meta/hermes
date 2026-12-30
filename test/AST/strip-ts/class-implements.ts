/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -parse-ts %s | %FileCheck --match-full-lines %s

class A {
  x(): number {
    return 1;
  }
}
class B extends A implements I, N.J<number> {
  y(): number {
    return 2;
  }
}
const C = class implements I {
  z(): number {
    return 3;
  }
};
print(new B().x(), new B().y(), new C().z());
// CHECK: 1 2 3
