/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O -fno-inline -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck --check-prefixes=CHECK,CHECK%jit_arch_prefix %s
// REQUIRES: jit

// The JIT computes with raw integers in general registers. In the loop, which is
// the block BB1, nothing is converted or called.

'use strict';

(function () {

function hash(n: i32): i32 {
  let h: i32 = 0;
  for (let i: i32 = 0; i < n; ++i)
    h = (h ^ i) & 1023;
  return h;
}

print(hash(5000));

})();

// CHECK-LABEL: {{^}}hash:
// CHECK: {{^}}BB1:
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECK: {{^}}// xor32 r
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECKX86: xor {{e[a-z]+|r[0-9]+d}}, {{e[a-z]+|r[0-9]+d}}
// CHECKARM64: eor w{{[0-9]+}}, w{{[0-9]+}}, w{{[0-9]+}}
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECK: {{^}}// and32 r
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECKX86: and {{e[a-z]+|r[0-9]+d}}, {{e[a-z]+|r[0-9]+d}}
// CHECKARM64: and w{{[0-9]+}}, w{{[0-9]+}}, w{{[0-9]+}}
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECK: {{^}}// add32 r
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECKX86: add {{e[a-z]+|r[0-9]+d}}, {{e[a-z]+|r[0-9]+d}}
// CHECKARM64: add w{{[0-9]+}}, w{{[0-9]+}}, w{{[0-9]+}}
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECK: {{^}}// j__less_i32 Lx, r
// CHECK-NOT: {{SLOW|call|blr|cvt}}
// CHECKX86: cmp {{e[a-z]+|r[0-9]+d}}, {{e[a-z]+|r[0-9]+d}}
// CHECKX86-NEXT: jl BB1
// CHECKARM64: cmp w{{[0-9]+}}, w{{[0-9]+}}
// CHECKARM64-NEXT: b.lt BB1
