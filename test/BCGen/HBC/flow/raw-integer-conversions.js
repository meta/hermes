/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -g0 -dump-bytecode %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// Arguments, results and fields are numbers. Conversions between them and raw
// integers that can be avoided are not in the bytecode.

'use strict';

(function () {

class P {
  x: i32;
  y: i32;
  constructor(x: i32, y: i32) {
    this.x = x;
    this.y = y;
  }
}

// The object is not needed, so its fields are raw integers in registers. The
// loop has no conversion.
function field(n: i32): i32 {
  'noinline';
  const p = new P(0, 1);
  for (let i: i32 = 0; i < n; ++i) p.x = p.x + p.y;
  return p.x;
}
// CHECK-LABEL:Function<field>(2 params, 5 registers, 1 numbers, 4 non-pointers):
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    ToBits32          r4, r0
// CHECK-NEXT:    LoadConstBits32   r3, 1
// CHECK-NEXT:    LoadConstZero     r1
// CHECK-NEXT:    LoadConstZero     r2
// CHECK-NEXT:    JNotLessI32       L1, r1, r4
// CHECK-NEXT:L2:
// CHECK-NEXT:    Add32             r1, r1, r3
// CHECK-NEXT:    Add32             r2, r2, r3
// CHECK-NEXT:    JLessI32          L2, r2, r4
// CHECK-NEXT:L1:
// CHECK-NEXT:    I32ToN            r0, r1
// CHECK-NEXT:    Ret               r0

// `return n` returns the parameter, and not the number that the raw integer is
// converted to.
function fib(n: i32): i32 {
  'noinline';
  return n < 2 ? n : fib(n - 1) + fib(n - 2);
}
// CHECK-LABEL:Function<fib>(2 params, 17 registers, 4 numbers, 3 non-pointers):
// CHECK-NEXT:Offset in debug table: source {{.*}}
// CHECK-NEXT:    LoadParam         r0, 1
// CHECK-NEXT:    ToBits32          r5, r0
// CHECK-NEXT:    LoadConstBits32   r4, 2
// CHECK-NEXT:    JLessI32          L1, r5, r4
// CHECK-NEXT:    GetParentEnvironment r7, 0
// CHECK-NEXT:    LoadFromEnvironment r7, r7, 0
// CHECK-NEXT:    LoadConstZero     r3
// CHECK-NEXT:    LoadConstBits32   r6, 1
// CHECK-NEXT:    Sub32             r6, r5, r6
// CHECK-NEXT:    I32ToN            r2, r6
// CHECK-NEXT:    Call2             r2, r7, r3, r2
// CHECK-NEXT:    Sub32             r4, r5, r4
// CHECK-NEXT:    I32ToN            r1, r4
// CHECK-NEXT:    Call2             r1, r7, r3, r1
// CHECK-NEXT:    ToBits32          r5, r1
// CHECK-NEXT:    ToBits32          r4, r2
// CHECK-NEXT:    Add32             r4, r4, r5
// CHECK-NEXT:    I32ToN            r0, r4
// CHECK-NEXT:L1:
// CHECK-NEXT:    Ret               r0

// The number that the cast is checked with is returned.
function fibCasts(m: number): number {
  'noinline';
  const n = (m: i32);
  return n < 2 ? n : (fibCasts(n - 1): i32) + (fibCasts(n - 2): i32);
}
// CHECK-LABEL:Function<fibCasts>(2 params, 17 registers, 4 numbers, 3 non-pointers):
// CHECK-NEXT:Offset in debug table: source {{.*}}
// CHECK-NEXT:    LoadParam         r1, 1
// CHECK-NEXT:    ToBits32          r5, r1
// CHECK-NEXT:    I32ToN            r0, r5
// CHECK-NEXT:    JStrictNotEqual   L1, r0, r1
// CHECK-NEXT:    LoadConstBits32   r4, 2
// CHECK-NEXT:    JLessI32          L2, r5, r4
// CHECK-NEXT:    GetParentEnvironment r7, 0
// CHECK-NEXT:    LoadFromEnvironment r7, r7, 1
// CHECK-NEXT:    LoadConstZero     r3
// CHECK-NEXT:    LoadConstBits32   r6, 1
// CHECK-NEXT:    Sub32             r6, r5, r6
// CHECK-NEXT:    I32ToN            r1, r6
// CHECK-NEXT:    Call2             r1, r7, r3, r1
// CHECK-NEXT:    Sub32             r4, r5, r4
// CHECK-NEXT:    I32ToN            r2, r4
// CHECK-NEXT:    Call2             r2, r7, r3, r2
// CHECK-NEXT:    ToBits32          r5, r2
// CHECK-NEXT:    ToBits32          r4, r1
// CHECK-NEXT:    Add32             r4, r4, r5
// CHECK-NEXT:    I32ToN            r0, r4
// CHECK-NEXT:L2:
// CHECK-NEXT:    Ret               r0
// CHECK-NEXT:L1:
// CHECK-NEXT:    LoadConstString   r8, "Checked cast fail"...
// CHECK-NEXT:    CallBuiltin       r7, "HermesBuiltin.throwTypeError", 2

// The compiler does not know the arguments.
const args: any = JSON.parse('[10, -5, 1.5]');
print(field(args[0]), fib(args[0]), fibCasts(args[0]));
print(field(args[1]), fib(args[1]), fibCasts(args[1]));
try {
  fibCasts(args[2]);
} catch (e) {
  print(e.message);
}
})();

// EXEC: 10 55 55
// EXEC-NEXT: 0 -5 -5
// EXEC-NEXT: Checked cast failed
