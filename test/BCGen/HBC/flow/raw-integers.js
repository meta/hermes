/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -fno-inline -g0 -dump-bytecode %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O -fno-inline -g0 -Xcheck-integer-overflow=1 -dump-bytecode %s | %FileCheck --check-prefix=NUMBER %s

// Bytecode computes with raw integers. Only what is stored in an object or an
// array, passed to a function, or used as a boolean value is converted. If
// overflow is checked, there are no raw integers.

// NUMBER-LABEL: Function<global>
// NUMBER-NOT: {{ (Add|Sub|Mul|And|Or|Xor|Shl|ShrI|ShrU|ToBits|LoadConstBits|FastArrayLoad|FastArrayStore)32 }}
// NUMBER-NOT: {{ (I32ToN|U32ToN|J[A-Za-z]*32(Long)?) }}

'use strict';

(function () {

class P {
  x: i32;
  constructor(x: i32) {
    this.x = x;
  }
}

function sumArray(a: number[], n: i32): number {
  let s: number = 0;
  for (let k: i32 = 0; k < 2; ++k)
    for (let i: i32 = 0; i < n; ++i)
      s += a[i];
  return s;
}
// CHECK-LABEL:Function<sumArray>(3 params, 9 registers, 2 numbers, 6 non-pointers):
// CHECK-NEXT:Offset in debug table: source {{.*}}
// CHECK-NEXT:    LoadParam         r8, 1
// CHECK-NEXT:    LoadParam         r0, 2
// CHECK-NEXT:    ToBits32          r6, r0
// CHECK-NEXT:    LoadConstBits32   r3, 1
// CHECK-NEXT:    LoadConstBits32   r7, 2
// CHECK-NEXT:    LoadConstZero     r4
// CHECK-NEXT:    LoadConstZero     r0
// CHECK-NEXT:L3:
// CHECK-NEXT:    LoadConstZero     r2
// CHECK-NEXT:    JNotLessI32       L1, r2, r6
// CHECK-NEXT:L2:
// CHECK-NEXT:    FastArrayLoad32   r1, r8, r2
// CHECK-NEXT:    AddN              r0, r0, r1
// CHECK-NEXT:    Add32             r2, r2, r3
// CHECK-NEXT:    JLessI32          L2, r2, r6
// CHECK-NEXT:L1:
// CHECK-NEXT:    Add32             r4, r4, r3
// CHECK-NEXT:    JLessI32          L3, r4, r7
// CHECK-NEXT:    Ret               r0

function hash(n: u32): u32 {
  let h: u32 = 0x811c9dc5;
  for (let i: u32 = 0; i < n; ++i)
    h = h * 31 + i;
  return h;
}
// CHECK-LABEL:Function<hash>(2 params, 7 registers, 1 numbers, 6 non-pointers):
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    ToBits32          r6, r0
// CHECK-NEXT:    LoadConstBits32   r1, -2128831035
// CHECK-NEXT:    LoadConstBits32   r4, 31
// CHECK-NEXT:    LoadConstBits32   r5, 1
// CHECK-NEXT:    LoadConstZero     r2
// CHECK-NEXT:    JNotLessU32       L1, r2, r6
// CHECK-NEXT:L2:
// CHECK-NEXT:    Mul32             r3, r1, r4
// CHECK-NEXT:    Add32             r1, r3, r2
// CHECK-NEXT:    Add32             r2, r2, r5
// CHECK-NEXT:    JLessU32          L2, r2, r6
// CHECK-NEXT:L1:
// CHECK-NEXT:    U32ToN            r0, r1
// CHECK-NEXT:    Ret               r0

function shifts(x: i32, y: i32): i32 {
  return ((x << y) | (x >> 3)) - (y & (x ^ -1));
}
// CHECK-LABEL:Function<shifts>(3 params, 5 registers, 1 numbers, 4 non-pointers):
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    ToBits32          r3, r0
// CHECK-NEXT:    LoadParam         r0, 2
// CHECK-NEXT:    ToBits32          r1, r0
// CHECK-NEXT:    LoadConstBits32   r2, -1
// CHECK-NEXT:    Xor32             r2, r3, r2
// CHECK-NEXT:    And32             r2, r1, r2
// CHECK-NEXT:    LoadConstBits32   r4, 3
// CHECK-NEXT:    ShrI32            r4, r3, r4
// CHECK-NEXT:    Shl32             r1, r3, r1
// CHECK-NEXT:    Or32              r1, r1, r4
// CHECK-NEXT:    Sub32             r1, r1, r2
// CHECK-NEXT:    I32ToN            r0, r1
// CHECK-NEXT:    Ret               r0

function branches(x: i32, y: i32, u: u32, v: u32): number {
  if (x === y) return 1;
  if (x <= y) return 2;
  if (u > v) return 3;
  if (u >= 7) return 4;
  return 5;
}
// CHECK-LABEL:Function<branches>(5 params, 3 registers, 1 numbers, 2 non-pointers):
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    ToBits32          r2, r0
// CHECK-NEXT:    LoadParam         r0, 2
// CHECK-NEXT:    ToBits32          r1, r0
// CHECK-NEXT:    JEqual32          L1, r2, r1
// CHECK-NEXT:    JNotLessI32       L2, r1, r2
// CHECK-NEXT:    LoadParam         r0, 3
// CHECK-NEXT:    ToBits32          r2, r0
// CHECK-NEXT:    LoadParam         r0, 4
// CHECK-NEXT:    ToBits32          r1, r0
// CHECK-NEXT:    JLessU32          L3, r1, r2
// CHECK-NEXT:    LoadConstBits32   r1, 7
// CHECK-NEXT:    JNotLessU32       L4, r2, r1
// CHECK-NEXT:    LoadConstUInt8    r0, 5
// CHECK-NEXT:    Ret               r0
// CHECK-NEXT:L4:
// CHECK-NEXT:    LoadConstUInt8    r0, 4
// CHECK-NEXT:    Ret               r0
// CHECK-NEXT:L3:
// CHECK-NEXT:    LoadConstUInt8    r0, 3
// CHECK-NEXT:    Ret               r0
// CHECK-NEXT:L2:
// CHECK-NEXT:    LoadConstUInt8    r0, 2
// CHECK-NEXT:    Ret               r0
// CHECK-NEXT:L1:
// CHECK-NEXT:    LoadConstUInt8    r0, 1
// CHECK-NEXT:    Ret               r0

// The result of the comparison is needed, so it is one of numbers.
function values(x: i32, y: i32): boolean {
  return x < y;
}
// CHECK-LABEL:Function<values>(3 params, 3 registers, 2 numbers, 1 non-pointers):
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    LoadParam         r1, 2
// CHECK-NEXT:    Less              r2, r0, r1
// CHECK-NEXT:    Ret               r2

function fields(p: P, n: i32): void {
  p.x = p.x + n;
}
// CHECK-LABEL:Function<fields>(3 params, 4 registers, 1 numbers, 2 non-pointers):
// CHECK-NEXT:    LoadParam         r3, 1
// CHECK-NEXT:    GetOwnBySlotIdx   r0, r3, 0
// CHECK-NEXT:    ToBits32          r2, r0
// CHECK-NEXT:    LoadParam         r0, 2
// CHECK-NEXT:    ToBits32          r1, r0
// CHECK-NEXT:    Add32             r1, r2, r1
// CHECK-NEXT:    I32ToN            r0, r1
// CHECK-NEXT:    PutOwnBySlotIdx   r3, r0, 0
// CHECK-NEXT:    LoadConstUndefined r1
// CHECK-NEXT:    Ret               r1

let captured: i32 = 0;
function increment(): void {
  captured++;
}
// CHECK-LABEL:Function<increment>(1 params, 3 registers, 0 numbers, 2 non-pointers):
// CHECK-NEXT:    GetParentEnvironment r2, 0
// CHECK-NEXT:    LoadFromEnvironment r1, r2, 0
// CHECK-NEXT:    LoadConstBits32   r0, 1
// CHECK-NEXT:    Add32             r0, r1, r0
// CHECK-NEXT:    StoreNPToEnvironment r2, 0, r0
// CHECK-NEXT:    LoadConstUndefined r0
// CHECK-NEXT:    Ret               r0

function unions(x: ?i32, y: ?i32, a: number[]): boolean {
  a[x ?? 7] = 1.5;
  return y == null;
}
// CHECK-LABEL:Function<unions>(4 params, 5 registers, 1 numbers, 3 non-pointers):
// CHECK-NEXT:Offset in debug table: source {{.*}}
// CHECK-NEXT:    LoadParam         r1, 1
// CHECK-NEXT:    JmpTypeOfIs       L1, r1, 32
// CHECK-NEXT:    Mov               r3, r1
// CHECK-NEXT:    Jmp               L2
// CHECK-NEXT:L1:
// CHECK-NEXT:    Mov               r0, r1
// CHECK-NEXT:    ToBits32          r3, r0
// CHECK-NEXT:L2:
// CHECK-NEXT:    LoadParam         r2, 2
// CHECK-NEXT:    JmpTypeOfIs       L3, r2, 32
// CHECK-NEXT:    Mov               r1, r2
// CHECK-NEXT:    Jmp               L4
// CHECK-NEXT:L3:
// CHECK-NEXT:    Mov               r0, r2
// CHECK-NEXT:    ToBits32          r1, r0
// CHECK-NEXT:L4:
// CHECK-NEXT:    LoadConstBits32   r2, 7
// CHECK-NEXT:    JmpTypeOfIs       L5, r3, 257
// CHECK-NEXT:    Mov               r2, r3
// CHECK-NEXT:L5:
// CHECK-NEXT:    LoadParam         r4, 3
// CHECK-NEXT:    LoadConstDouble   r0, 1.5
// CHECK-NEXT:    FastArrayStore32  r4, r2, r0
// CHECK-NEXT:    TypeOfIs          r1, r1, 257
// CHECK-NEXT:    Ret               r1

function digits(x: u32): number {
  return x % 10;
}
// CHECK-LABEL:Function<digits>(2 params, 2 registers, 2 numbers, 0 non-pointers):
// CHECK-NEXT:    LoadParam         r1, 1
// CHECK-NEXT:    LoadConstUInt8    r0, 10
// CHECK-NEXT:    Mod               r0, r1, r0
// CHECK-NEXT:    Ret               r0

globalThis.functions = [
  P, sumArray, hash, shifts, branches, values, fields, increment, unions, digits,
];

})();
