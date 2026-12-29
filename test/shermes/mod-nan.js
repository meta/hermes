/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// The remainder of a division by NaN is NaN, whatever else the C compiler knows
// about the operands. If clang knows that a is not infinite and b is not 0, it
// takes fmod(a, b) to be a number.

(function () {
  "use strict";

  function literal(x) {
    "noinline";
    return ((x << 3) >>> 0) % NaN;
  }

  // Whether the divisor is NaN is only known at run time.
  function unknown(x, d) {
    "noinline";
    d = +d;
    if (d === 0)
      return "zero";
    // Only NaN is not equal to itself.
    return ((x << 3) >>> 0) % d !== ((x << 3) >>> 0) % d;
  }

  print(literal(1));
// CHECK: NaN
  print(unknown(1, NaN), unknown(1, 3), unknown(1, 0));
// CHECK-NEXT: true false zero
})();
