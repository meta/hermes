/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-ir %s | %FileCheck %s
// RUN: %hermesc -O -dump-lir %s | %FileCheck --check-prefix=LIR %s

// A conversion of a number to a 32-bit integer has no side effects, and does
// nothing if the number is such an integer already.

function twice(x) {
  return (x | 0) | 0;
}
// CHECK-LABEL:function twice(x: any)
// CHECK:       %1 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:       ReturnInst %1: int32

function twiceUnsigned(x) {
  return (x >>> 0) >>> 0;
}
// CHECK-LABEL:function twiceUnsigned(x: any)
// CHECK:       %1 = AsUint32Inst (:uint32) %0: any
// CHECK-NEXT:       ReturnInst %1: uint32

// The second conversion changes numbers from 2^31 on.
function unsignedThenSigned(x) {
  return (x >>> 0) | 0;
}
// CHECK-LABEL:function unsignedThenSigned(x: any)
// CHECK:       %1 = AsUint32Inst (:uint32) %0: any
// CHECK-NEXT:  %2 = AsInt32Inst (:int32) %1: uint32
// CHECK-NEXT:       ReturnInst %2: int32

// It does not change numbers below 2^31.
function remainder(x) {
  return ((x >>> 0) % 10) | 0;
}
// CHECK-LABEL:function remainder(x: any)
// CHECK:       %1 = AsUint32Inst (:uint32) %0: any
// CHECK-NEXT:  %2 = FModuloInst (:uint31) %1: uint32, 10: uint31
// CHECK-NEXT:       ReturnInst %2: uint31

// The conversion of x to a number stays, because x can be an object.
function unused(x) {
  (+x) | 0;
  (+x) >>> 0;
  return 1;
}
// CHECK-LABEL:function unused(x: any)
// CHECK:       %1 = AsNumberInst (:number) %0: any
// CHECK-NEXT:  %2 = AsNumberInst (:number) %0: any
// CHECK-NEXT:       ReturnInst 1: uint31

function unusedAny(x) {
  x | 0;
  x >>> 0;
  return 1;
}
// CHECK-LABEL:function unusedAny(x: any)
// CHECK:       %1 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:  %2 = AsUint32Inst (:uint32) %0: any
// CHECK-NEXT:       ReturnInst 1: uint31

// CodeMotion moves the conversion past the call.
function branches(x, c, f) {
  x = +x;
  if (c) {
    f();
    return (x | 0) + 1;
  } else {
    return (x | 0) + 2;
  }
}
// LIR-LABEL:function branches(x: any, c: any, f: any)
// LIR:         [[X:%[0-9]+]] = AsNumberInst (:number)
// LIR:         [[I:%[0-9]+]] = AsInt32Inst (:int32) [[X]]: number
// LIR:         CondBranchInst
// LIR-NOT:     AsInt32Inst
// LIR:         FAddInst (:number) [[I]]: int32
// LIR-NOT:     AsInt32Inst
// LIR:         FAddInst (:number) [[I]]: int32
// LIR:       function_end

function loop(x, f) {
  x = +x;
  for (;;) {
    f(x >>> 0);
    f(x >>> 0);
  }
}
// LIR-LABEL:function loop(x: any, f: any)
// LIR:         [[X:%[0-9]+]] = AsNumberInst (:number)
// LIR:         [[U:%[0-9]+]] = AsUint32Inst (:uint32) [[X]]: number
// LIR:       %BB1:
// LIR-NOT:     AsUint32Inst
// LIR:       function_end
