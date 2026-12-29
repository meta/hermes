/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -Xcheck-integer-overflow -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// An operand of a bit operation that is `+`, `-`, `*` or unary `-` is never
// checked for overflow, also not the ones in its operands. All of it is computed
// on raw integers if the result on doubles would be exact, and else on doubles.

'use strict';

(function () {

const P = 31;

function raw(h: i32, u: u32, c: boolean, n: number): void {
  let x1 = (h * P + u) | 0;
  let x2 = (u + h) >>> 0;
  let x3 = 1 << (h - -u);
  let x4 = ~(h + (c ? 1 : -4194303));
  h ^= u - h;
  n &= h + 1;
  // The result can be 2^53, the largest possible one.
  let x5 = (h * 4194304) | 0;
  let x6 = (u * 2097152) | 0;
}

function doubles(a: i32, b: i32, u: u32, n: number, x: any): void {
  let x1 = (a * b) | 0;
  let x2 = ((a + b) * u) | 0;
  // The result can be 2^53 + 1. A u32 can be larger than an i32.
  let x3 = (a * 4194304 + 1) | 0;
  let x7 = (u * 4194304) | 0;
  // The largest literal counts.
  let x8 = (a * (x ? 1 : 4194305)) | 0;
  let x9 = (a * (x ? -4194305 : 1)) | 0;
  let x4 = (a * 0.5) | 0;
  let x5 = (a * b - (n + a * u)) >>> 0;
  a |= u * u;
  // The product with 0 of a value without a bound.
  let x6 = (0 * (a * b)) | 0;
}

// Bit operations on JavaScript values.
function anyOperand(a: i32, x: any): void {
  let x1 = x | (a + 1);
  let x2: i32 = -(a * a) ^ x;
  let x3 = (a + 1 + x) | 0;
  let x4 = ~(a + 1 + x);
  x &= a - 1;
}

// Everything else ends the operand, and what is in it is checked.
function checked(a: i32, u: u32, f: (i32) => i32): void {
  let x1 = (u += 1) >>> 0;
  let x2 = (a++ - 1) | 0;
  let x3 = f(a + 1) | 0;
  let x4 = (a + 1: number) | 0;
}

});

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %1: any
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:  %4 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %5 = UnionNarrowTrustedInst (:exactObject()) %4: object
// CHECK-NEXT:  %6 = CallInst [njsf] (:any) %3: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: exactObject()
// CHECK-NEXT:       StoreStackInst %6: any, %1: any
// CHECK-NEXT:  %8 = LoadStackInst (:any) %1: any
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [exports: any]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %" 1#"(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [P: number, raw: function((int32, uint32, boolean, number) => undefined), doubles: function((int32, int32, uint32, number, any=) => undefined), anyOperand: function((int32, any=) => undefined), checked: function((int32, uint32, function((int32) => int32)) => undefined)]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 31: uint31, [%VS2.P]: number
// CHECK-NEXT:  %3 = CreateFunctionInst (:function((int32, uint32, boolean, number) => undefined)) %1: environment, %VS2: any, %raw(): functionCode((int32, uint32, boolean, number) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: function((int32, uint32, boolean, number) => undefined), [%VS2.raw]: function((int32, uint32, boolean, number) => undefined)
// CHECK-NEXT:  %5 = CreateFunctionInst (:function((int32, int32, uint32, number, any=) => undefined)) %1: environment, %VS2: any, %doubles(): functionCode((int32, int32, uint32, number, any=) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: function((int32, int32, uint32, number, any=) => undefined), [%VS2.doubles]: function((int32, int32, uint32, number, any=) => undefined)
// CHECK-NEXT:  %7 = CreateFunctionInst (:function((int32, any=) => undefined)) %1: environment, %VS2: any, %anyOperand(): functionCode((int32, any=) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: function((int32, any=) => undefined), [%VS2.anyOperand]: function((int32, any=) => undefined)
// CHECK-NEXT:  %9 = CreateFunctionInst (:function((int32, uint32, function((int32) => int32)) => undefined)) %1: environment, %VS2: any, %checked(): functionCode((int32, uint32, function((int32) => int32)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: function((int32, uint32, function((int32) => int32)) => undefined), [%VS2.checked]: function((int32, uint32, function((int32) => int32)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, 31: uint31, [%VS2.P]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [h: bits32, u: bits32, c: boolean, n: number, x1: bits32, x2: bits32, x3: bits32, x4: bits32, x5: bits32, x6: bits32]

// CHECK:function raw(h: int32, u: uint32, c: boolean, n: number): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %h: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS3.h]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS3.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: boolean, [%VS3.c]: boolean
// CHECK-NEXT:  %10 = LoadParamInst (:number) %n: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: number, [%VS3.n]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x4]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x5]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x6]: bits32
// CHECK-NEXT:  %18 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %19 = SBitsToNumberInst (:int32) %18: bits32
// CHECK-NEXT:  %20 = LoadFrameInst (:number) %0: environment, [%VS2.P]: number
// CHECK-NEXT:  %21 = FMultiplyInst (:number) %19: int32, %20: number
// CHECK-NEXT:  %22 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %23 = UBitsToNumberInst (:uint32) %22: bits32
// CHECK-NEXT:  %24 = FAddInst (:number) %21: number, %23: uint32
// CHECK-NEXT:  %25 = NumberToBitsInst (:bits32) %24: number
// CHECK-NEXT:  %26 = BOrInst (:bits32) %25: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: bits32, [%VS3.x1]: bits32
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %30 = BAddInst (:bits32) %28: bits32, %29: bits32
// CHECK-NEXT:  %31 = UShrInst (:bits32) %30: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %31: bits32, [%VS3.x2]: bits32
// CHECK-NEXT:  %33 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %35 = BSubInst (:bits32) 0: bits32, %34: bits32
// CHECK-NEXT:  %36 = BSubInst (:bits32) %33: bits32, %35: bits32
// CHECK-NEXT:  %37 = BShlInst (:bits32) 1: bits32, %36: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %37: bits32, [%VS3.x3]: bits32
// CHECK-NEXT:  %39 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %40 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %40: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %44 = PhiInst (:bits32) 1: bits32, %BB2, -4194303: bits32, %BB1
// CHECK-NEXT:  %45 = BAddInst (:bits32) %39: bits32, %44: bits32
// CHECK-NEXT:  %46 = BXorInst (:bits32) %45: bits32, -1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %46: bits32, [%VS3.x4]: bits32
// CHECK-NEXT:  %48 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %49 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %50 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %51 = BSubInst (:bits32) %49: bits32, %50: bits32
// CHECK-NEXT:  %52 = BXorInst (:bits32) %48: bits32, %51: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %52: bits32, [%VS3.h]: bits32
// CHECK-NEXT:  %54 = LoadFrameInst (:number) %1: environment, [%VS3.n]: number
// CHECK-NEXT:  %55 = NumberToBitsInst (:bits32) %54: number
// CHECK-NEXT:  %56 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %57 = BAddInst (:bits32) %56: bits32, 1: bits32
// CHECK-NEXT:  %58 = BAndInst (:bits32) %55: bits32, %57: bits32
// CHECK-NEXT:  %59 = SBitsToNumberInst (:int32) %58: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %59: int32, [%VS3.n]: number
// CHECK-NEXT:  %61 = LoadFrameInst (:bits32) %1: environment, [%VS3.h]: bits32
// CHECK-NEXT:  %62 = BMulInst (:bits32) %61: bits32, 4194304: bits32
// CHECK-NEXT:  %63 = BOrInst (:bits32) %62: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %63: bits32, [%VS3.x5]: bits32
// CHECK-NEXT:  %65 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %66 = BMulInst (:bits32) %65: bits32, 2097152: bits32
// CHECK-NEXT:  %67 = BOrInst (:bits32) %66: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %67: bits32, [%VS3.x6]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [a: bits32, b: bits32, u: bits32, n: number, x: any, x1: bits32, x2: bits32, x3: bits32, x7: bits32, x8: bits32, x9: bits32, x4: bits32, x5: number, x6: bits32]

// CHECK:function doubles(a: int32, b: int32, u: uint32, n: number, x: any): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %a: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS4.a]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %b: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS4.b]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:number) %n: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: number, [%VS4.n]: number
// CHECK-NEXT:  %13 = LoadParamInst (:any) %x: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: any, [%VS4.x]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x7]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x8]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x9]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x4]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS4.x5]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.x6]: bits32
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %25 = SBitsToNumberInst (:int32) %24: bits32
// CHECK-NEXT:  %26 = LoadFrameInst (:bits32) %1: environment, [%VS4.b]: bits32
// CHECK-NEXT:  %27 = SBitsToNumberInst (:int32) %26: bits32
// CHECK-NEXT:  %28 = FMultiplyInst (:number) %25: int32, %27: int32
// CHECK-NEXT:  %29 = NumberToBitsInst (:bits32) %28: number
// CHECK-NEXT:  %30 = BOrInst (:bits32) %29: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %30: bits32, [%VS4.x1]: bits32
// CHECK-NEXT:  %32 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %33 = SBitsToNumberInst (:int32) %32: bits32
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS4.b]: bits32
// CHECK-NEXT:  %35 = SBitsToNumberInst (:int32) %34: bits32
// CHECK-NEXT:  %36 = FAddInst (:number) %33: int32, %35: int32
// CHECK-NEXT:  %37 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %38 = UBitsToNumberInst (:uint32) %37: bits32
// CHECK-NEXT:  %39 = FMultiplyInst (:number) %36: number, %38: uint32
// CHECK-NEXT:  %40 = NumberToBitsInst (:bits32) %39: number
// CHECK-NEXT:  %41 = BOrInst (:bits32) %40: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %41: bits32, [%VS4.x2]: bits32
// CHECK-NEXT:  %43 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %44 = SBitsToNumberInst (:int32) %43: bits32
// CHECK-NEXT:  %45 = FMultiplyInst (:number) %44: int32, 4194304: uint31
// CHECK-NEXT:  %46 = FAddInst (:number) %45: number, 1: uint31
// CHECK-NEXT:  %47 = NumberToBitsInst (:bits32) %46: number
// CHECK-NEXT:  %48 = BOrInst (:bits32) %47: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %48: bits32, [%VS4.x3]: bits32
// CHECK-NEXT:  %50 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %51 = UBitsToNumberInst (:uint32) %50: bits32
// CHECK-NEXT:  %52 = FMultiplyInst (:number) %51: uint32, 4194304: uint31
// CHECK-NEXT:  %53 = NumberToBitsInst (:bits32) %52: number
// CHECK-NEXT:  %54 = BOrInst (:bits32) %53: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %54: bits32, [%VS4.x7]: bits32
// CHECK-NEXT:  %56 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %57 = SBitsToNumberInst (:int32) %56: bits32
// CHECK-NEXT:  %58 = LoadFrameInst (:any) %1: environment, [%VS4.x]: any
// CHECK-NEXT:        CondBranchInst %58: any, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %62 = PhiInst (:uint31) 1: uint31, %BB2, 4194305: uint31, %BB1
// CHECK-NEXT:  %63 = FMultiplyInst (:number) %57: int32, %62: uint31
// CHECK-NEXT:  %64 = NumberToBitsInst (:bits32) %63: number
// CHECK-NEXT:  %65 = BOrInst (:bits32) %64: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %65: bits32, [%VS4.x8]: bits32
// CHECK-NEXT:  %67 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %68 = SBitsToNumberInst (:int32) %67: bits32
// CHECK-NEXT:  %69 = LoadFrameInst (:any) %1: environment, [%VS4.x]: any
// CHECK-NEXT:        CondBranchInst %69: any, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %73 = PhiInst (:int32) -4194305: int32, %BB5, 1: uint31, %BB4
// CHECK-NEXT:  %74 = FMultiplyInst (:number) %68: int32, %73: int32
// CHECK-NEXT:  %75 = NumberToBitsInst (:bits32) %74: number
// CHECK-NEXT:  %76 = BOrInst (:bits32) %75: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %76: bits32, [%VS4.x9]: bits32
// CHECK-NEXT:  %78 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %79 = SBitsToNumberInst (:int32) %78: bits32
// CHECK-NEXT:  %80 = FMultiplyInst (:number) %79: int32, 0.5: number
// CHECK-NEXT:  %81 = NumberToBitsInst (:bits32) %80: number
// CHECK-NEXT:  %82 = BOrInst (:bits32) %81: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %82: bits32, [%VS4.x4]: bits32
// CHECK-NEXT:  %84 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %85 = SBitsToNumberInst (:int32) %84: bits32
// CHECK-NEXT:  %86 = LoadFrameInst (:bits32) %1: environment, [%VS4.b]: bits32
// CHECK-NEXT:  %87 = SBitsToNumberInst (:int32) %86: bits32
// CHECK-NEXT:  %88 = FMultiplyInst (:number) %85: int32, %87: int32
// CHECK-NEXT:  %89 = LoadFrameInst (:number) %1: environment, [%VS4.n]: number
// CHECK-NEXT:  %90 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %91 = SBitsToNumberInst (:int32) %90: bits32
// CHECK-NEXT:  %92 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %93 = UBitsToNumberInst (:uint32) %92: bits32
// CHECK-NEXT:  %94 = FMultiplyInst (:number) %91: int32, %93: uint32
// CHECK-NEXT:  %95 = FAddInst (:number) %89: number, %94: number
// CHECK-NEXT:  %96 = FSubtractInst (:number) %88: number, %95: number
// CHECK-NEXT:  %97 = BinaryUnsignedRightShiftInst (:any) %96: number, 0: uint31
// CHECK-NEXT:  %98 = CheckedTypeCastInst (:number) %97: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %98: number, [%VS4.x5]: number
// CHECK-NEXT:  %100 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %101 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %102 = UBitsToNumberInst (:uint32) %101: bits32
// CHECK-NEXT:  %103 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %104 = UBitsToNumberInst (:uint32) %103: bits32
// CHECK-NEXT:  %105 = FMultiplyInst (:number) %102: uint32, %104: uint32
// CHECK-NEXT:  %106 = NumberToBitsInst (:bits32) %105: number
// CHECK-NEXT:  %107 = BOrInst (:bits32) %100: bits32, %106: bits32
// CHECK-NEXT:         StoreFrameInst %1: environment, %107: bits32, [%VS4.a]: bits32
// CHECK-NEXT:  %109 = LoadFrameInst (:bits32) %1: environment, [%VS4.a]: bits32
// CHECK-NEXT:  %110 = SBitsToNumberInst (:int32) %109: bits32
// CHECK-NEXT:  %111 = LoadFrameInst (:bits32) %1: environment, [%VS4.b]: bits32
// CHECK-NEXT:  %112 = SBitsToNumberInst (:int32) %111: bits32
// CHECK-NEXT:  %113 = FMultiplyInst (:number) %110: int32, %112: int32
// CHECK-NEXT:  %114 = FMultiplyInst (:number) 0: uint31, %113: number
// CHECK-NEXT:  %115 = NumberToBitsInst (:bits32) %114: number
// CHECK-NEXT:  %116 = BOrInst (:bits32) %115: bits32, 0: bits32
// CHECK-NEXT:         StoreFrameInst %1: environment, %116: bits32, [%VS4.x6]: bits32
// CHECK-NEXT:         ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [a: bits32, x: any, x1: number, x2: bits32, x3: number, x4: any]

// CHECK:function anyOperand(a: int32, x: any): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %a: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS5.a]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: any, [%VS5.x]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS5.x1]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS5.x2]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS5.x3]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS5.x4]: any
// CHECK-NEXT:  %11 = LoadFrameInst (:any) %1: environment, [%VS5.x]: any
// CHECK-NEXT:  %12 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:  %14 = FAddInst (:number) %13: int32, 1: uint31
// CHECK-NEXT:  %15 = BinaryOrInst (:any) %11: any, %14: number
// CHECK-NEXT:  %16 = CheckedTypeCastInst (:number) %15: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: number, [%VS5.x1]: number
// CHECK-NEXT:  %18 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %19 = SBitsToNumberInst (:int32) %18: bits32
// CHECK-NEXT:  %20 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %21 = SBitsToNumberInst (:int32) %20: bits32
// CHECK-NEXT:  %22 = FMultiplyInst (:number) %19: int32, %21: int32
// CHECK-NEXT:  %23 = FNegate (:number) %22: number
// CHECK-NEXT:  %24 = LoadFrameInst (:any) %1: environment, [%VS5.x]: any
// CHECK-NEXT:  %25 = BinaryXorInst (:any) %23: number, %24: any
// CHECK-NEXT:  %26 = UnionNarrowTrustedInst (:int32) %25: any
// CHECK-NEXT:  %27 = NumberToBitsInst (:bits32) %26: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %27: bits32, [%VS5.x2]: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %30 = SBitsToNumberInst (:int32) %29: bits32
// CHECK-NEXT:  %31 = FAddInst (:number) %30: int32, 1: uint31
// CHECK-NEXT:  %32 = LoadFrameInst (:any) %1: environment, [%VS5.x]: any
// CHECK-NEXT:  %33 = BinaryAddInst (:any) %31: number, %32: any
// CHECK-NEXT:  %34 = BinaryOrInst (:any) %33: any, 0: uint31
// CHECK-NEXT:  %35 = CheckedTypeCastInst (:number) %34: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %35: number, [%VS5.x3]: number
// CHECK-NEXT:  %37 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %38 = SBitsToNumberInst (:int32) %37: bits32
// CHECK-NEXT:  %39 = FAddInst (:number) %38: int32, 1: uint31
// CHECK-NEXT:  %40 = LoadFrameInst (:any) %1: environment, [%VS5.x]: any
// CHECK-NEXT:  %41 = BinaryAddInst (:any) %39: number, %40: any
// CHECK-NEXT:  %42 = UnaryTildeInst (:any) %41: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %42: any, [%VS5.x4]: any
// CHECK-NEXT:  %44 = LoadFrameInst (:any) %1: environment, [%VS5.x]: any
// CHECK-NEXT:  %45 = LoadFrameInst (:bits32) %1: environment, [%VS5.a]: bits32
// CHECK-NEXT:  %46 = SBitsToNumberInst (:int32) %45: bits32
// CHECK-NEXT:  %47 = FSubtractInst (:number) %46: int32, 1: uint31
// CHECK-NEXT:  %48 = BinaryAndInst (:any) %44: any, %47: number
// CHECK-NEXT:  %49 = CheckedTypeCastInst (:number) %48: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: number, [%VS5.x]: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [a: bits32, u: bits32, f: function((int32) => int32), x1: bits32, x2: bits32, x3: bits32, x4: number]

// CHECK:function checked(a: int32, u: uint32, f: function((int32) => int32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %a: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS6.a]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS6.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:function((int32) => int32)) %f: function((int32) => int32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: function((int32) => int32), [%VS6.f]: function((int32) => int32)
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS6.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS6.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS6.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS6.x4]: number
// CHECK-NEXT:  %14 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %15 = BAddInst (:bits32) %14: bits32, 1: bits32
// CHECK-NEXT:  %16 = UBitsToNumberInst (:uint32) %14: bits32
// CHECK-NEXT:  %17 = FAddInst (:number) %16: uint32, 1: uint31
// CHECK-NEXT:  %18 = UBitsToNumberInst (:uint32) %15: bits32
// CHECK-NEXT:  %19 = FNotEqualInst (:boolean) %18: uint32, %17: number
// CHECK-NEXT:        CondBranchInst %19: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS6.u]: bits32
// CHECK-NEXT:  %23 = UShrInst (:bits32) %15: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %23: bits32, [%VS6.x1]: bits32
// CHECK-NEXT:  %25 = LoadFrameInst (:bits32) %1: environment, [%VS6.a]: bits32
// CHECK-NEXT:  %26 = BAddInst (:bits32) %25: bits32, 1: bits32
// CHECK-NEXT:  %27 = SBitsToNumberInst (:int32) %25: bits32
// CHECK-NEXT:  %28 = FAddInst (:number) %27: int32, 1: uint31
// CHECK-NEXT:  %29 = SBitsToNumberInst (:int32) %26: bits32
// CHECK-NEXT:  %30 = FNotEqualInst (:boolean) %29: int32, %28: number
// CHECK-NEXT:        CondBranchInst %30: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: bits32, [%VS6.a]: bits32
// CHECK-NEXT:  %34 = BSubInst (:bits32) %25: bits32, 1: bits32
// CHECK-NEXT:  %35 = BOrInst (:bits32) %34: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %35: bits32, [%VS6.x2]: bits32
// CHECK-NEXT:  %37 = LoadFrameInst (:function((int32) => int32)) %1: environment, [%VS6.f]: function((int32) => int32)
// CHECK-NEXT:  %38 = LoadFrameInst (:bits32) %1: environment, [%VS6.a]: bits32
// CHECK-NEXT:  %39 = BAddInst (:bits32) %38: bits32, 1: bits32
// CHECK-NEXT:  %40 = SBitsToNumberInst (:int32) %38: bits32
// CHECK-NEXT:  %41 = FAddInst (:number) %40: int32, 1: uint31
// CHECK-NEXT:  %42 = SBitsToNumberInst (:int32) %39: bits32
// CHECK-NEXT:  %43 = FNotEqualInst (:boolean) %42: int32, %41: number
// CHECK-NEXT:        CondBranchInst %43: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %46 = SBitsToNumberInst (:int32) %39: bits32
// CHECK-NEXT:  %47 = CallInst [njsf] (:int32) %37: function((int32) => int32), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %46: int32
// CHECK-NEXT:  %48 = NumberToBitsInst (:bits32) %47: int32
// CHECK-NEXT:  %49 = BOrInst (:bits32) %48: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: bits32, [%VS6.x3]: bits32
// CHECK-NEXT:  %51 = LoadFrameInst (:bits32) %1: environment, [%VS6.a]: bits32
// CHECK-NEXT:  %52 = BAddInst (:bits32) %51: bits32, 1: bits32
// CHECK-NEXT:  %53 = SBitsToNumberInst (:int32) %51: bits32
// CHECK-NEXT:  %54 = FAddInst (:number) %53: int32, 1: uint31
// CHECK-NEXT:  %55 = SBitsToNumberInst (:int32) %52: bits32
// CHECK-NEXT:  %56 = FNotEqualInst (:boolean) %55: int32, %54: number
// CHECK-NEXT:        CondBranchInst %56: boolean, %BB7, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %59 = SBitsToNumberInst (:int32) %52: bits32
// CHECK-NEXT:  %60 = CheckedTypeCastInst (:number) %59: int32, type(number)
// CHECK-NEXT:  %61 = BinaryOrInst (:any) %60: number, 0: uint31
// CHECK-NEXT:  %62 = CheckedTypeCastInst (:number) %61: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %62: number, [%VS6.x4]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
