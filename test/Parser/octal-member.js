/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: (! printf '010.5;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=FRACTION
// RUN: (! printf '010e1;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=EXPONENT
// RUN: (! printf '010E1;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=EXPONENT
// RUN: (! printf '0_1.0;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=OCTALSEP
// RUN: (! printf '09_1.5;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECIMALSEP

// A number that starts with a zero is an integer if it is octal.
010.x;
// CHECK: "object":{"type":"NumericLiteral","value":8,"raw":"010"},"property":{"type":"Identifier","name":"x"}
00.y();
// CHECK-SAME: "object":{"type":"NumericLiteral","value":0,"raw":"00"},"property":{"type":"Identifier","name":"y"}
09.5.z;
// CHECK-SAME: "object":{"type":"NumericLiteral","value":9.5,"raw":"09.5"},"property":{"type":"Identifier","name":"z"}

// FRACTION: :1:4: error: ';' expected
// EXPONENT: :1:1: error: invalid numeric literal
// OCTALSEP: :1:1: error: Numeric separator cannot be used in literal after leading 0
// DECIMALSEP: :1:1: error: invalid numeric literal
