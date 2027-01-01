/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -parse-ts -transform-ts %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy -parse-ts -transform-ts %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Od -lazy -parse-ts -transform-ts %s | %FileCheck %s --match-full-lines

// The keys and the superclass of a class are strict, also if the function around
// it isn't. So the functions in them must be parsed again in strict mode. This
// is an interface declaration only in strict mode.

class A {
  static [({
    m() {
      interface
        I { a: string }
      return 'key';
    },
  }).m()]() {
    return 1;
  }
}
print(A.key());
// CHECK: 1

class B extends (function() {
  interface
    I { a: string }
  return Object;
})() {}
print(new B() instanceof Object);
// CHECK-NEXT: true
