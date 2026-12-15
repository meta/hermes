/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -fno-inline -O -dump-bytecode %s | %FileCheckOrRegen --match-full-lines %s

"use strict";

function bench (lc, fc) {
    // Ensure we still emit compare/branch instructions.
    lc = +lc;
    fc = +fc;
    var n, fact;
    var res = 0;
    while (--lc >= 0) {
        n = fc;
        fact = n;
        while (--n > 1)
            fact *= n;
        res += fact;
    }
    return res;
}

print(bench(4e6, 100))

// Auto-generated content below. Please do not modify manually.

// CHECK:Bytecode File Information:
// CHECK-NEXT:  Bytecode version number: {{.*}}
// CHECK-NEXT:  Source hash: {{.*}}
// CHECK-NEXT:  Function count: 2
// CHECK-NEXT:  String count: 3
// CHECK-NEXT:  BigInt count: 0
// CHECK-NEXT:  String Kind Entry count: 2
// CHECK-NEXT:  RegExp count: 0
// CHECK-NEXT:  StringSwitchImm count: 0
// CHECK-NEXT:  Key buffer size (bytes): 0
// CHECK-NEXT:  Value buffer size (bytes): 0
// CHECK-NEXT:  Shape table count: 1
// CHECK-NEXT:  Segment ID: 0
// CHECK-NEXT:  CommonJS module count: 0
// CHECK-NEXT:  CommonJS module count (static): 0
// CHECK-NEXT:  Function source count: 0
// CHECK-NEXT:  Bytecode options:
// CHECK-NEXT:    staticBuiltins: 0
// CHECK-NEXT:    cjsModulesStaticallyResolved: 0

// CHECK:Global String Table:
// CHECK-NEXT:s0[ASCII, 0..5]: global
// CHECK-NEXT:i1[ASCII, 6..10] #20300996: bench
// CHECK-NEXT:i2[ASCII, 11..15] #A689F65B: print

// CHECK:Object Shape Table:
// CHECK-NEXT:0[0, 0]

// CHECK:Function<global>(1 params, 15 registers, 2 numbers, 1 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0000
// CHECK-NEXT:    DeclareGlobalVar  "bench"
// CHECK-NEXT:    GetGlobalObject   r3
// CHECK-NEXT:    LoadConstUndefined r2
// CHECK-NEXT:    CreateClosure     r4, r2, Function<bench>
// CHECK-NEXT:    PutByIdStrict     r3, r4, 0, "bench"
// CHECK-NEXT:    TryGetById        r4, r3, 0, "print"
// CHECK-NEXT:    GetByIdShort      r3, r3, 1, "bench"
// CHECK-NEXT:    LoadConstUInt8    r0, 100
// CHECK-NEXT:    LoadConstInt      r1, 4000000
// CHECK-NEXT:    Call3             r3, r3, r2, r1, r0
// CHECK-NEXT:    Call2             r3, r4, r2, r3
// CHECK-NEXT:    Ret               r3

// CHECK:Function<bench>(3 params, 12 registers, 11 numbers, 0 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0018
// CHECK-NEXT:    LoadParam         r11, 1
// CHECK-NEXT:    ToNumber          r6, r11
// CHECK-NEXT:    LoadParam         r11, 2
// CHECK-NEXT:    ToNumber          r7, r11
// CHECK-NEXT:    LoadConstUInt8    r3, 1
// CHECK-NEXT:    SubN              r4, r6, r3
// CHECK-NEXT:    LoadConstZero     r9
// CHECK-NEXT:    SubN              r8, r7, r3
// CHECK-NEXT:    LoadConstZero     r5
// CHECK-NEXT:    LoadConstZero     r6
// CHECK-NEXT:    JNotLessEqualN    L1, r6, r4
// CHECK-NEXT:L4:
// CHECK-NEXT:    Mov               r1, r7
// CHECK-NEXT:    Mov               r2, r1
// CHECK-NEXT:    Mov               r0, r8
// CHECK-NEXT:    JNotLessN         L2, r3, r0
// CHECK-NEXT:L3:
// CHECK-NEXT:    MulN              r1, r1, r0
// CHECK-NEXT:    SubN              r0, r0, r3
// CHECK-NEXT:    Mov               r2, r1
// CHECK-NEXT:    JLessN            L3, r3, r0
// CHECK-NEXT:L2:
// CHECK-NEXT:    AddN              r5, r5, r2
// CHECK-NEXT:    SubN              r4, r4, r3
// CHECK-NEXT:    Mov               r6, r5
// CHECK-NEXT:    JLessEqualN       L4, r9, r4
// CHECK-NEXT:L1:
// CHECK-NEXT:    Ret               r6

// CHECK:Debug filename table:
// CHECK-NEXT:  0: {{.*}}interp-dispatch.js

// CHECK:Debug file table:
// CHECK-NEXT:  source table offset 0x0000: filename id 0

// CHECK:Debug source table:
// CHECK-NEXT:  0x0000  function idx 0, starts at line 10 col 1
// CHECK-NEXT:    bc 0: line 10 col 1
// CHECK-NEXT:    bc 14: line 10 col 1
// CHECK-NEXT:    bc 20: line 28 col 1
// CHECK-NEXT:    bc 26: line 28 col 7
// CHECK-NEXT:    bc 40: line 28 col 12
// CHECK-NEXT:    bc 46: line 28 col 6
// CHECK-NEXT:  0x0018  function idx 1, starts at line 12 col 1
// CHECK-NEXT:    bc 3: line 14 col 10
// CHECK-NEXT:    bc 9: line 15 col 10
// CHECK-NEXT:  0x0023  end of debug source table
