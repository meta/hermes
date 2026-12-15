/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-bytecode %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// The live interval of a loop phi has a hole between its last use and the MOV
// at the end of the loop that writes its next value. When the next value lives
// entirely in that hole, coalescing must put it in the phi's register, so that
// `up` and `last` are updated in place and the loop needs only one MOV (for
// `cur`, whose old value is still the store index after the new one is
// computed).

function stencil(x, w) {
  var cur = 1, up = 0, last = x[0];
  for (var i = 0; i < w; i++) {
    last = x[cur] = last + x[++cur] + x[++up];
  }
}

var a = [1, 2, 3, 4, 5, 6];
stencil(a, 4);
print(a.join(','));
// EXEC: 1,6,13,22,33,6

// Auto-generated content below. Please do not modify manually.

// CHECK:Bytecode File Information:
// CHECK-NEXT:  Bytecode version number: {{.*}}
// CHECK-NEXT:  Source hash: {{.*}}
// CHECK-NEXT:  Function count: 2
// CHECK-NEXT:  String count: 6
// CHECK-NEXT:  BigInt count: 0
// CHECK-NEXT:  String Kind Entry count: 2
// CHECK-NEXT:  RegExp count: 0
// CHECK-NEXT:  StringSwitchImm count: 0
// CHECK-NEXT:  Key buffer size (bytes): 0
// CHECK-NEXT:  Value buffer size (bytes): 25
// CHECK-NEXT:  Shape table count: 1
// CHECK-NEXT:  Segment ID: 0
// CHECK-NEXT:  CommonJS module count: 0
// CHECK-NEXT:  CommonJS module count (static): 0
// CHECK-NEXT:  Function source count: 0
// CHECK-NEXT:  Bytecode options:
// CHECK-NEXT:    staticBuiltins: 0
// CHECK-NEXT:    cjsModulesStaticallyResolved: 0

// CHECK:Global String Table:
// CHECK-NEXT:s0[ASCII, 0..0]: ,
// CHECK-NEXT:s1[ASCII, 1..6]: global
// CHECK-NEXT:i2[ASCII, 5..5] #00018270: a
// CHECK-NEXT:i3[ASCII, 7..10] #874F77A9: join
// CHECK-NEXT:i4[ASCII, 11..15] #A689F65B: print
// CHECK-NEXT:i5[ASCII, 16..22] #75180F1D: stencil

// CHECK:Literal Value Buffer:
// CHECK-NEXT:[int 1]
// CHECK-NEXT:[int 2]
// CHECK-NEXT:[int 3]
// CHECK-NEXT:[int 4]
// CHECK-NEXT:[int 5]
// CHECK-NEXT:[int 6]

// CHECK:Object Shape Table:
// CHECK-NEXT:0[0, 0]

// CHECK:Function<global>(1 params, 16 registers, 1 numbers, 1 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0000
// CHECK-NEXT:    DeclareGlobalVar  "stencil"
// CHECK-NEXT:    DeclareGlobalVar  "a"
// CHECK-NEXT:    GetGlobalObject   r2
// CHECK-NEXT:    LoadConstUndefined r1
// CHECK-NEXT:    CreateClosure     r3, r1, Function<stencil>
// CHECK-NEXT:    PutByIdLoose      r2, r3, 0, "stencil"
// CHECK-NEXT:    NewArrayWithBuffer r3, 6, 6, 0
// CHECK-NEXT:    PutByIdLoose      r2, r3, 1, "a"
// CHECK-NEXT:    GetByIdShort      r4, r2, 0, "stencil"
// CHECK-NEXT:    GetByIdShort      r3, r2, 1, "a"
// CHECK-NEXT:    LoadConstUInt8    r0, 4
// CHECK-NEXT:    Call3             r3, r4, r1, r3, r0
// CHECK-NEXT:    TryGetById        r3, r2, 2, "print"
// CHECK-NEXT:    GetByIdShort      r5, r2, 1, "a"
// CHECK-NEXT:    GetByIdShort      r4, r5, 3, "join"
// CHECK-NEXT:    LoadConstString   r2, ","
// CHECK-NEXT:    Call2             r2, r4, r5, r2
// CHECK-NEXT:    Call2             r2, r3, r1, r2
// CHECK-NEXT:    Ret               r2

// CHECK:Function<stencil>(3 params, 11 registers, 5 numbers, 1 non-pointers):
// CHECK-NEXT:Offset in debug table: source 0x0029
// CHECK-NEXT:    LoadParam         r8, 1
// CHECK-NEXT:    LoadParam         r7, 2
// CHECK-NEXT:    GetByIndex        r6, r8, 0
// CHECK-NEXT:    LoadConstZero     r2
// CHECK-NEXT:    Less              r5, r2, r7
// CHECK-NEXT:    LoadConstUInt8    r3, 1
// CHECK-NEXT:    LoadConstZero     r1
// CHECK-NEXT:    LoadConstZero     r0
// CHECK-NEXT:    Mov               r2, r3
// CHECK-NEXT:    JmpFalse          L1, r5
// CHECK-NEXT:L2:
// CHECK-NEXT:    AddN              r4, r2, r3
// CHECK-NEXT:    GetByVal          r9, r8, r4
// CHECK-NEXT:    Add               r10, r6, r9
// CHECK-NEXT:    AddN              r0, r0, r3
// CHECK-NEXT:    GetByVal          r9, r8, r0
// CHECK-NEXT:    Add               r6, r10, r9
// CHECK-NEXT:    PutByValLoose     r8, r2, r6
// CHECK-NEXT:    AddN              r1, r1, r3
// CHECK-NEXT:    Mov               r2, r4
// CHECK-NEXT:    JLess             L2, r1, r7
// CHECK-NEXT:L1:
// CHECK-NEXT:    LoadConstUndefined r5
// CHECK-NEXT:    Ret               r5

// CHECK:Debug filename table:
// CHECK-NEXT:  0: {{.*}}coalesce_interval_holes.js

// CHECK:Debug file table:
// CHECK-NEXT:  source table offset 0x0000: filename id 0

// CHECK:Debug source table:
// CHECK-NEXT:  0x0000  function idx 0, starts at line 18 col 1
// CHECK-NEXT:    bc 0: line 18 col 1
// CHECK-NEXT:    bc 5: line 18 col 1
// CHECK-NEXT:    bc 19: line 18 col 1
// CHECK-NEXT:    bc 33: line 25 col 7
// CHECK-NEXT:    bc 39: line 26 col 1
// CHECK-NEXT:    bc 44: line 26 col 9
// CHECK-NEXT:    bc 52: line 26 col 8
// CHECK-NEXT:    bc 58: line 27 col 1
// CHECK-NEXT:    bc 64: line 27 col 7
// CHECK-NEXT:    bc 69: line 27 col 13
// CHECK-NEXT:    bc 78: line 27 col 13
// CHECK-NEXT:    bc 83: line 27 col 6
// CHECK-NEXT:  0x0029  function idx 1, starts at line 18 col 1
// CHECK-NEXT:    bc 6: line 19 col 32
// CHECK-NEXT:    bc 12: line 20 col 19
// CHECK-NEXT:    bc 33: line 21 col 29
// CHECK-NEXT:    bc 37: line 21 col 21
// CHECK-NEXT:    bc 45: line 21 col 40
// CHECK-NEXT:    bc 49: line 21 col 21
// CHECK-NEXT:    bc 53: line 21 col 19
// CHECK-NEXT:    bc 64: line 20 col 3
// CHECK-NEXT:  0x0046  end of debug source table
