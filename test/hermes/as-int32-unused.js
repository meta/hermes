/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// The conversion of a value that is not a number to a 32-bit integer can run
// code or throw, so it happens even if its result is not used.

var calls = 0;
var counter = {
  valueOf: function () {
    ++calls;
    return 5;
  },
};

function signedUnused(x) {
  x | 0;
  return calls;
}
print("signed", signedUnused(counter), signedUnused(counter));
// CHECK:signed 1 2

function unsignedUnused(x) {
  x >>> 0;
  return calls;
}
print("unsigned", unsignedUnused(counter), unsignedUnused(counter));
// CHECK-NEXT:unsigned 3 4

function tryUnused(f, x) {
  try {
    f(x);
    return "no error";
  } catch (e) {
    return e.name;
  }
}
print("number", tryUnused(signedUnused, 1.5), tryUnused(unsignedUnused, 1.5));
// CHECK-NEXT:number no error no error
print(
  "symbol",
  tryUnused(signedUnused, Symbol("s")),
  tryUnused(unsignedUnused, Symbol("s"))
);
// CHECK-NEXT:symbol TypeError TypeError
// `|` cannot mix a BigInt and a number, and there is no `>>>` for a BigInt.
print("bigint", tryUnused(signedUnused, 1n), tryUnused(unsignedUnused, 1n));
// CHECK-NEXT:bigint TypeError TypeError

// The compiler knows the operand here.
function literalBigInt() {
  1n >>> 0;
}
print("literal", tryUnused(literalBigInt));
// CHECK-NEXT:literal TypeError
