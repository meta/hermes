/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-bytecode %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// An accumulator used after its loop: the phi after the loop is written by a
// copy of the accumulator at the end of every iteration. The accumulator's
// interval and the exit phi's interval overlap only where both hold the same
// value, so they must share a register: the loop updates `p` and `s` in place
// and needs no MOV, and the returns read the accumulator directly.

function product(n) {
  var p = n;
  while (--n > 1) p *= n;
  return p;
}

function sumTo(n) {
  var s = 0;
  for (var i = 0; i < n; i++) s += i;
  return s;
}

print(product(6), product(1), sumTo(5), sumTo(0));
// EXEC: 720 1 10 0

// Auto-generated content below. Please do not modify manually.

// CHECK:Bytecode File Information:
// CHECK-NEXT:  Bytecode version number: {{.*}}
// CHECK-NEXT:  Source hash: {{.*}}
// CHECK-NEXT:  Function count: 3
// CHECK-NEXT:  String count: 4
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
// CHECK-NEXT:i1[ASCII, 6..10] #A689F65B: print
// CHECK-NEXT:i2[ASCII, 11..17] #3AB719B9: product
// CHECK-NEXT:i3[ASCII, 18..22] #535499B1: sumTo

// CHECK:Object Shape Table:
// CHECK-NEXT:0[0, 0]

// CHECK:Function<global>(1 params, 19 registers, 1 numbers, 1 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0000
// CHECK-NEXT:    DeclareGlobalVar  "product"
// CHECK-NEXT:    DeclareGlobalVar  "sumTo"
// CHECK-NEXT:    GetGlobalObject   r2
// CHECK-NEXT:    LoadConstUndefined r1
// CHECK-NEXT:    CreateClosure     r3, r1, Function<product>
// CHECK-NEXT:    PutByIdLoose      r2, r3, 0, "product"
// CHECK-NEXT:    CreateClosure     r3, r1, Function<sumTo>
// CHECK-NEXT:    PutByIdLoose      r2, r3, 1, "sumTo"
// CHECK-NEXT:    TryGetById        r6, r2, 0, "print"
// CHECK-NEXT:    GetByIdShort      r3, r2, 1, "product"
// CHECK-NEXT:    LoadConstUInt8    r0, 6
// CHECK-NEXT:    Call2             r5, r3, r1, r0
// CHECK-NEXT:    GetByIdShort      r3, r2, 1, "product"
// CHECK-NEXT:    LoadConstUInt8    r0, 1
// CHECK-NEXT:    Call2             r9, r3, r1, r0
// CHECK-NEXT:    GetByIdShort      r3, r2, 2, "sumTo"
// CHECK-NEXT:    LoadConstUInt8    r0, 5
// CHECK-NEXT:    Call2             r8, r3, r1, r0
// CHECK-NEXT:    GetByIdShort      r2, r2, 2, "sumTo"
// CHECK-NEXT:    LoadConstZero     r0
// CHECK-NEXT:    Call2             r7, r2, r1, r0
// CHECK-NEXT:    LoadConstUndefined r11
// CHECK-NEXT:    Mov               r10, r5
// CHECK-NEXT:    Call              r2, r6, 5
// CHECK-NEXT:    Ret               r2

// CHECK:Function<product>(2 params, 3 registers, 1 numbers, 0 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0030
// CHECK-NEXT:    LoadParam         r1, 1
// CHECK-NEXT:    Dec               r2, r1
// CHECK-NEXT:    LoadConstUInt8    r0, 1
// CHECK-NEXT:    JNotGreater       L1, r2, r0
// CHECK-NEXT:L2:
// CHECK-NEXT:    Mul               r1, r1, r2
// CHECK-NEXT:    Dec               r2, r2
// CHECK-NEXT:    JGreater          L2, r2, r0
// CHECK-NEXT:L1:
// CHECK-NEXT:    Ret               r1

// CHECK:Function<sumTo>(2 params, 5 registers, 3 numbers, 1 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x003e
// CHECK-NEXT:    LoadParam         r4, 1
// CHECK-NEXT:    LoadConstZero     r1
// CHECK-NEXT:    Less              r3, r1, r4
// CHECK-NEXT:    LoadConstUInt8    r2, 1
// CHECK-NEXT:    LoadConstZero     r0
// CHECK-NEXT:    JmpFalse          L1, r3
// CHECK-NEXT:L2:
// CHECK-NEXT:    AddN              r0, r0, r1
// CHECK-NEXT:    AddN              r1, r1, r2
// CHECK-NEXT:    JLess             L2, r1, r4
// CHECK-NEXT:L1:
// CHECK-NEXT:    Ret               r0

// CHECK:Debug filename table:
// CHECK-NEXT:  0: {{.*}}coalesce_copies.js

// CHECK:Debug file table:
// CHECK-NEXT:  source table offset 0x0000: filename id 0

// CHECK:Debug source table:
// CHECK-NEXT:  0x0000  function idx 0, starts at line 17 col 1
// CHECK-NEXT:    bc 0: line 17 col 1
// CHECK-NEXT:    bc 5: line 17 col 1
// CHECK-NEXT:    bc 19: line 17 col 1
// CHECK-NEXT:    bc 30: line 17 col 1
// CHECK-NEXT:    bc 36: line 29 col 1
// CHECK-NEXT:    bc 42: line 29 col 7
// CHECK-NEXT:    bc 50: line 29 col 14
// CHECK-NEXT:    bc 55: line 29 col 19
// CHECK-NEXT:    bc 63: line 29 col 26
// CHECK-NEXT:    bc 68: line 29 col 31
// CHECK-NEXT:    bc 76: line 29 col 36
// CHECK-NEXT:    bc 81: line 29 col 41
// CHECK-NEXT:    bc 88: line 29 col 46
// CHECK-NEXT:    bc 98: line 29 col 6
// CHECK-NEXT:  0x0030  function idx 1, starts at line 17 col 1
// CHECK-NEXT:    bc 3: line 19 col 10
// CHECK-NEXT:    bc 13: line 19 col 21
// CHECK-NEXT:    bc 17: line 19 col 10
// CHECK-NEXT:  0x003e  function idx 2, starts at line 23 col 1
// CHECK-NEXT:    bc 5: line 25 col 19
// CHECK-NEXT:    bc 25: line 25 col 19
// CHECK-NEXT:  0x0049  end of debug source table
