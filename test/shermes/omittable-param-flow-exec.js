/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A function with a nullable parameter flows into a function type whose
// parameter is optional: the nullable parameter is omittable, and its IR
// signature flags it optional. Leaving out the argument passes undefined.

function main(): void {
  function k(x: ?number): number {
    return x == null ? -1 : x;
  }
  const g: (x?: number) => number = k;
  print(g(), g(2));
}
main();

// CHECK: -1 2
