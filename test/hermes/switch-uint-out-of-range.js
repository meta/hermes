/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// A dense switch from 0 compiles to UIntSwitchImm. Operands that are not
// uint32 integers must reach the default, including those whose low 32 bits
// name a case.

function dense(x) {
  switch (x) {
    case 0: return "c0";
    case 1: return "c1";
    case 2: return "c2";
    case 3: return "c3";
    case 4: return "c4";
    case 5: return "c5";
    case 6: return "c6";
    case 7: return "c7";
    case 8: return "c8";
    case 9: return "c9";
    default: return "def";
  }
}

var inputs = [
  ["Infinity", Infinity],
  ["-Infinity", -Infinity],
  ["NaN", NaN],
  ["2**32", 2 ** 32],
  ["2**32+1", 2 ** 32 + 1],
  ["-(2**32-1)", -(2 ** 32 - 1)],
  ["2**32-1", 2 ** 32 - 1],
  ["-1", -1],
  ["0.5", 0.5],
  ["10", 10],
  ["-0", -0],
  ["0", 0],
  ["9", 9],
];
for (var i = 0; i < inputs.length; ++i)
  print(inputs[i][0], dense(inputs[i][1]));

// CHECK: Infinity def
// CHECK-NEXT: -Infinity def
// CHECK-NEXT: NaN def
// CHECK-NEXT: 2**32 def
// CHECK-NEXT: 2**32+1 def
// CHECK-NEXT: -(2**32-1) def
// CHECK-NEXT: 2**32-1 def
// CHECK-NEXT: -1 def
// CHECK-NEXT: 0.5 def
// CHECK-NEXT: 10 def
// CHECK-NEXT: -0 c0
// CHECK-NEXT: 0 c0
// CHECK-NEXT: 9 c9
