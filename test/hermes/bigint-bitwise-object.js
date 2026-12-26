/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -non-strict -O0 -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// An object operand of &, | and ^ can convert to a BigInt, so the result can be
// a BigInt too, and `typeof` must not be folded to "number".

(function () {
  function toBigInt(value) {
    return {valueOf: function () { return value; }};
  }

  function objectOnLeft(value) {
    var o = toBigInt(value);
    return [typeof (o & 1n), typeof (o | 1n), typeof (o ^ 1n)].join();
  }

  function objectOnRight(value) {
    var o = toBigInt(value);
    return [typeof (1n & o), typeof (1n | o), typeof (1n ^ o)].join();
  }

  function objectOnBothSides(value) {
    var o = toBigInt(value);
    return [typeof (o & o), typeof (o | o), typeof (o ^ o)].join();
  }

  // Arithmetic on the result must not assume that it is a number.
  function square(value) {
    var x = toBigInt(value) & 7n;
    return x * x;
  }

  print(objectOnLeft(3n));
  // CHECK: bigint,bigint,bigint
  print(objectOnRight(3n));
  // CHECK-NEXT: bigint,bigint,bigint
  print(objectOnBothSides(3n));
  // CHECK-NEXT: bigint,bigint,bigint
  print(square(3n) === 9n);
  // CHECK-NEXT: true
})();
