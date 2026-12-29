/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %shermes -Os -dump-ir %s | %FileCheck --match-full-lines %s
// REQUIRES: shermes

// Operations on numbers are done on raw 32-bit integers where that is cheaper.
// test/shermes/convert-to-bits32.js runs the same operations.

// Everything in this loop is raw except i, which is a double.
function xorShift(n, x) {
  x = x | 0;
  for (var i = 0; i < n; ++i) {
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
  }
  return x;
}

// The addition and multiplication wrap, because only the low bits are used, and
// i is an integer.
function polynomial(n, h) {
  h = h | 0;
  for (var i = 0; i < n; i = (i + 1) | 0) h = (h * 31 + i) | 0;
  return h;
}

// The conversion of i stays in the loop.
function sumOfRemainders(n, s) {
  s = s | 0;
  for (var i = 0; i < n; ++i) s = (s + (i >>> 0) % 7) | 0;
  return s;
}

// A comparison and a phi of unsigned integers.
function greatestDivisor(x, y) {
  var a = x >>> 0, b = y >>> 0;
  while (b) {
    var rest = a;
    while (rest >= b) rest = (rest - b) >>> 0;
    a = b;
    b = rest;
  }
  return a;
}

// The product can need more than 53 bits, so it is not a raw one.
function multiplyLow(x, y) {
  return (((x | 0) * (y | 0)) | 0) ^ 1;
}

// The sum is used as a number too.
function sumUsedTwice(x, y, f) {
  var t = (x | 0) + (y | 0);
  f(t);
  return ((t + 1) | 0) ^ 1;
}

// Nothing to gain: this is nothing but a conversion.
function toUnsigned(x) {
  return +x >>> 0;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "xorShift": string
// CHECK-NEXT:       DeclareGlobalVarInst "polynomial": string
// CHECK-NEXT:       DeclareGlobalVarInst "sumOfRemainders": string
// CHECK-NEXT:       DeclareGlobalVarInst "greatestDivisor": string
// CHECK-NEXT:       DeclareGlobalVarInst "multiplyLow": string
// CHECK-NEXT:       DeclareGlobalVarInst "sumUsedTwice": string
// CHECK-NEXT:       DeclareGlobalVarInst "toUnsigned": string
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %xorShift(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %7: untypedFunction, globalObject: object, "xorShift": string
// CHECK-NEXT:  %9 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %polynomial(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %9: untypedFunction, globalObject: object, "polynomial": string
// CHECK-NEXT:  %11 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %sumOfRemainders(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %11: untypedFunction, globalObject: object, "sumOfRemainders": string
// CHECK-NEXT:  %13 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %greatestDivisor(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %13: untypedFunction, globalObject: object, "greatestDivisor": string
// CHECK-NEXT:  %15 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %multiplyLow(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %15: untypedFunction, globalObject: object, "multiplyLow": string
// CHECK-NEXT:  %17 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %sumUsedTwice(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %17: untypedFunction, globalObject: object, "sumUsedTwice": string
// CHECK-NEXT:  %19 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %toUnsigned(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %19: untypedFunction, globalObject: object, "toUnsigned": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function xorShift(n: any, x: any): int32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %2 = AsInt32Inst (:int32) %1: any
// CHECK-NEXT:  %3 = BinaryLessThanInst (:boolean) 0: uint31, %0: any
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       CondBranchInst %3: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:number) 0: uint31, %BB0, %14: number, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %4: bits32, %BB0, %13: bits32, %BB1
// CHECK-NEXT:  %8 = BShlInst (:bits32) %7: bits32, 13: bits32
// CHECK-NEXT:  %9 = BXorInst (:bits32) %7: bits32, %8: bits32
// CHECK-NEXT:  %10 = UShrInst (:bits32) %9: bits32, 17: bits32
// CHECK-NEXT:  %11 = BXorInst (:bits32) %9: bits32, %10: bits32
// CHECK-NEXT:  %12 = BShlInst (:bits32) %11: bits32, 5: bits32
// CHECK-NEXT:  %13 = BXorInst (:bits32) %11: bits32, %12: bits32
// CHECK-NEXT:  %14 = FAddInst (:number) %6: number, 1: uint31
// CHECK-NEXT:  %15 = BinaryLessThanInst (:boolean) %14: number, %0: any
// CHECK-NEXT:        CondBranchInst %15: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %17 = PhiInst (:bits32) %4: bits32, %BB0, %13: bits32, %BB1
// CHECK-NEXT:  %18 = SBitsToNumberInst (:int32) %17: bits32
// CHECK-NEXT:        ReturnInst %18: int32
// CHECK-NEXT:function_end

// CHECK:function polynomial(n: any, h: any): int32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %h: any
// CHECK-NEXT:  %2 = AsInt32Inst (:int32) %1: any
// CHECK-NEXT:  %3 = BinaryLessThanInst (:boolean) 0: uint31, %0: any
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       CondBranchInst %3: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:bits32) 0: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %4: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %8 = BMulInst (:bits32) %7: bits32, 31: bits32
// CHECK-NEXT:  %9 = BAddInst (:bits32) %8: bits32, %6: bits32
// CHECK-NEXT:  %10 = BAddInst (:bits32) %6: bits32, 1: bits32
// CHECK-NEXT:  %11 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:  %12 = BinaryLessThanInst (:boolean) %11: int32, %0: any
// CHECK-NEXT:        CondBranchInst %12: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = PhiInst (:bits32) %4: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %15 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:        ReturnInst %15: int32
// CHECK-NEXT:function_end

// CHECK:function sumOfRemainders(n: any, s: any): int32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %s: any
// CHECK-NEXT:  %2 = AsInt32Inst (:int32) %1: any
// CHECK-NEXT:  %3 = BinaryLessThanInst (:boolean) 0: uint31, %0: any
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       CondBranchInst %3: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:number) 0: uint31, %BB0, %11: number, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %4: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %6: number
// CHECK-NEXT:  %9 = UModInst (:bits32) %8: bits32, 7: bits32
// CHECK-NEXT:  %10 = BAddInst (:bits32) %7: bits32, %9: bits32
// CHECK-NEXT:  %11 = FAddInst (:number) %6: number, 1: uint31
// CHECK-NEXT:  %12 = BinaryLessThanInst (:boolean) %11: number, %0: any
// CHECK-NEXT:        CondBranchInst %12: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = PhiInst (:bits32) %4: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %15 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:        ReturnInst %15: int32
// CHECK-NEXT:function_end

// CHECK:function greatestDivisor(x: any, y: any): uint32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = AsUint32Inst (:uint32) %0: any
// CHECK-NEXT:  %3 = AsUint32Inst (:uint32) %1: any
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %3: uint32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %2: uint32
// CHECK-NEXT:       CondBranchInst %3: uint32, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %7 = PhiInst (:bits32) %4: bits32, %BB0, %18: bits32, %BB4
// CHECK-NEXT:  %8 = PhiInst (:bits32) %5: bits32, %BB0, %7: bits32, %BB4
// CHECK-NEXT:  %9 = ULessEqInst (:boolean) %7: bits32, %8: bits32
// CHECK-NEXT:        CondBranchInst %9: boolean, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %11 = PhiInst (:bits32) %5: bits32, %BB0, %7: bits32, %BB4
// CHECK-NEXT:  %12 = UBitsToNumberInst (:uint32) %11: bits32
// CHECK-NEXT:        ReturnInst %12: uint32
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %14 = PhiInst (:bits32) %8: bits32, %BB1, %15: bits32, %BB3
// CHECK-NEXT:  %15 = BSubInst (:bits32) %14: bits32, %7: bits32
// CHECK-NEXT:  %16 = ULessEqInst (:boolean) %7: bits32, %15: bits32
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB3, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %18 = PhiInst (:bits32) %8: bits32, %BB1, %15: bits32, %BB3
// CHECK-NEXT:  %19 = BNeqInst (:boolean) %18: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %19: boolean, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function multiplyLow(x: any, y: any): int32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:  %3 = AsInt32Inst (:int32) %1: any
// CHECK-NEXT:  %4 = FMultiplyInst (:number) %2: int32, %3: int32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: number
// CHECK-NEXT:  %6 = BXorInst (:bits32) %5: bits32, 1: bits32
// CHECK-NEXT:  %7 = SBitsToNumberInst (:int32) %6: bits32
// CHECK-NEXT:       ReturnInst %7: int32
// CHECK-NEXT:function_end

// CHECK:function sumUsedTwice(x: any, y: any, f: any): int32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = LoadParamInst (:any) %f: any
// CHECK-NEXT:  %3 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:  %4 = AsInt32Inst (:int32) %1: any
// CHECK-NEXT:  %5 = FAddInst (:number) %3: int32, %4: int32
// CHECK-NEXT:  %6 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: number
// CHECK-NEXT:  %7 = NumberToBitsInst (:bits32) %5: number
// CHECK-NEXT:  %8 = BAddInst (:bits32) %7: bits32, 1: bits32
// CHECK-NEXT:  %9 = BXorInst (:bits32) %8: bits32, 1: bits32
// CHECK-NEXT:  %10 = SBitsToNumberInst (:int32) %9: bits32
// CHECK-NEXT:        ReturnInst %10: int32
// CHECK-NEXT:function_end

// CHECK:function toUnsigned(x: any): uint32
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = AsNumberInst (:number) %0: any
// CHECK-NEXT:  %2 = AsUint32Inst (:uint32) %1: number
// CHECK-NEXT:       ReturnInst %2: uint32
// CHECK-NEXT:function_end
