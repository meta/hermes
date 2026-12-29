/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir -typed -fno-std-globals -O0 %s | %FileCheckOrRegen --match-full-lines %s

// A variable with the type of a number literal can hold any number, because a
// cast from `any` does not check which one it is.

'use strict';

(function () {

// The result of the operator is an integer, so the operand is checked.
function add(i: i32, one: 1): i32 {
  return i + one;
}
// The remainder is computed on numbers, and the result is checked.
function mod(u: u32, seven: 7): u32 {
  return u % seven;
}
// The result has the type of the operator in JavaScript, and it is checked that
// it is in the range of the other type.
function mask(i: i32, bits: 255): u32 {
  return i & bits;
}
function shift(u: u32, count: 1): i32 {
  return u >>> count;
}
// These are computed on numbers.
function less(i: i32, one: 1): boolean {
  return i < one;
}
function product(i: i32, three: 3): i32 {
  return (i * three) | 0;
}

// Literals in the source are what their type says.
function literals(c: boolean, i: i32, u: u32): void {
  i += c ? 1 : 0;
  u = u % (c, 7);
  u = i & (c ? 255 : 15);
  i = u >>> (c ? 1 : 2);
  c = i < (c ? -1 : 1);
  i = (i * (c ? 3 : -5)) | 0;
}

})();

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
// CHECK-NEXT:  %5 = CallInst [njsf] (:any) %4: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [add: function((int32, number) => int32), mod: function((uint32, number) => uint32), mask: function((int32, number) => uint32), shift: function((uint32, number) => int32), less: function((int32, number) => boolean), product: function((int32, number) => int32), literals: function((boolean, int32, uint32) => undefined)]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = CreateFunctionInst (:function((int32, number) => int32)) %1: environment, %VS2: any, %add(): functionCode((int32, number) => int32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: function((int32, number) => int32), [%VS2.add]: function((int32, number) => int32)
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((uint32, number) => uint32)) %1: environment, %VS2: any, %mod(): functionCode((uint32, number) => uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((uint32, number) => uint32), [%VS2.mod]: function((uint32, number) => uint32)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((int32, number) => uint32)) %1: environment, %VS2: any, %mask(): functionCode((int32, number) => uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((int32, number) => uint32), [%VS2.mask]: function((int32, number) => uint32)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((uint32, number) => int32)) %1: environment, %VS2: any, %shift(): functionCode((uint32, number) => int32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: function((uint32, number) => int32), [%VS2.shift]: function((uint32, number) => int32)
// CHECK-NEXT:  %10 = CreateFunctionInst (:function((int32, number) => boolean)) %1: environment, %VS2: any, %less(): functionCode((int32, number) => boolean)
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: function((int32, number) => boolean), [%VS2.less]: function((int32, number) => boolean)
// CHECK-NEXT:  %12 = CreateFunctionInst (:function((int32, number) => int32)) %1: environment, %VS2: any, %product(): functionCode((int32, number) => int32)
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: function((int32, number) => int32), [%VS2.product]: function((int32, number) => int32)
// CHECK-NEXT:  %14 = CreateFunctionInst (:function((boolean, int32, uint32) => undefined)) %1: environment, %VS2: any, %literals(): functionCode((boolean, int32, uint32) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: function((boolean, int32, uint32) => undefined), [%VS2.literals]: function((boolean, int32, uint32) => undefined)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [i: bits32, one: number]

// CHECK:function add(i: int32, one: number): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %one: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS3.one]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:number) %1: environment, [%VS3.one]: number
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: number
// CHECK-NEXT:  %10 = SBitsToNumberInst (:int32) %9: bits32
// CHECK-NEXT:  %11 = FNotEqualInst (:boolean) %10: int32, %8: number
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = BAddInst (:bits32) %7: bits32, %9: bits32
// CHECK-NEXT:  %15 = SBitsToNumberInst (:int32) %7: bits32
// CHECK-NEXT:  %16 = SBitsToNumberInst (:int32) %9: bits32
// CHECK-NEXT:  %17 = FAddInst (:number) %15: int32, %16: int32
// CHECK-NEXT:  %18 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:  %19 = FNotEqualInst (:boolean) %18: int32, %17: number
// CHECK-NEXT:        CondBranchInst %19: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %22 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:        ReturnInst %22: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [u: bits32, seven: number]

// CHECK:function mod(u: uint32, seven: number): uint32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %seven: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS4.seven]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:number) %1: environment, [%VS4.seven]: number
// CHECK-NEXT:  %9 = UBitsToNumberInst (:uint32) %7: bits32
// CHECK-NEXT:  %10 = FModuloInst (:number) %9: uint32, %8: number
// CHECK-NEXT:  %11 = NumberToBitsInst (:bits32) %10: number
// CHECK-NEXT:  %12 = UBitsToNumberInst (:uint32) %11: bits32
// CHECK-NEXT:  %13 = FNotEqualInst (:boolean) %12: uint32, %10: number
// CHECK-NEXT:        CondBranchInst %13: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        ReturnInst %12: uint32
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [i: bits32, bits: number]

// CHECK:function mask(i: int32, bits: number): uint32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS5.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %bits: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS5.bits]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:number) %1: environment, [%VS5.bits]: number
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: number
// CHECK-NEXT:  %10 = BAndInst (:bits32) %7: bits32, %9: bits32
// CHECK-NEXT:  %11 = SLessInst (:boolean) %10: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = UBitsToNumberInst (:uint32) %10: bits32
// CHECK-NEXT:        ReturnInst %14: uint32
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [u: bits32, count: number]

// CHECK:function shift(u: uint32, count: number): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS6.u]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %count: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS6.count]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:number) %1: environment, [%VS6.count]: number
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: number
// CHECK-NEXT:  %10 = UShrInst (:bits32) %7: bits32, %9: bits32
// CHECK-NEXT:  %11 = SLessInst (:boolean) %10: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:        ReturnInst %14: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [i: bits32, one: number]

// CHECK:function less(i: int32, one: number): boolean [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS7.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %one: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS7.one]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %8 = SBitsToNumberInst (:int32) %7: bits32
// CHECK-NEXT:  %9 = LoadFrameInst (:number) %1: environment, [%VS7.one]: number
// CHECK-NEXT:  %10 = BinaryLessThanInst (:boolean) %8: int32, %9: number
// CHECK-NEXT:        ReturnInst %10: boolean
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [i: bits32, three: number]

// CHECK:function product(i: int32, three: number): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS8.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %three: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS8.three]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %8 = SBitsToNumberInst (:int32) %7: bits32
// CHECK-NEXT:  %9 = LoadFrameInst (:number) %1: environment, [%VS8.three]: number
// CHECK-NEXT:  %10 = FMultiplyInst (:number) %8: int32, %9: number
// CHECK-NEXT:  %11 = NumberToBitsInst (:bits32) %10: number
// CHECK-NEXT:  %12 = BOrInst (:bits32) %11: bits32, 0: bits32
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:        ReturnInst %13: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS9 [c: boolean, i: bits32, u: bits32]

// CHECK:function literals(c: boolean, i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS9: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: boolean, [%VS9.c]: boolean
// CHECK-NEXT:  %4 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: bits32, [%VS9.i]: bits32
// CHECK-NEXT:  %7 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: bits32, [%VS9.u]: bits32
// CHECK-NEXT:  %10 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %11 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %15 = PhiInst (:bits32) 1: bits32, %BB2, 0: bits32, %BB1
// CHECK-NEXT:  %16 = BAddInst (:bits32) %10: bits32, %15: bits32
// CHECK-NEXT:  %17 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:  %18 = SBitsToNumberInst (:int32) %15: bits32
// CHECK-NEXT:  %19 = FAddInst (:number) %17: int32, %18: int32
// CHECK-NEXT:  %20 = SBitsToNumberInst (:int32) %16: bits32
// CHECK-NEXT:  %21 = FNotEqualInst (:boolean) %20: int32, %19: number
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB4, %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: bits32, [%VS9.i]: bits32
// CHECK-NEXT:  %25 = LoadFrameInst (:bits32) %1: environment, [%VS9.u]: bits32
// CHECK-NEXT:  %26 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:  %27 = UModInst (:bits32) %25: bits32, 7: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %27: bits32, [%VS9.u]: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %30 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:        CondBranchInst %30: boolean, %BB7, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %34 = PhiInst (:bits32) 255: bits32, %BB7, 15: bits32, %BB6
// CHECK-NEXT:  %35 = BAndInst (:bits32) %29: bits32, %34: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %35: bits32, [%VS9.u]: bits32
// CHECK-NEXT:  %37 = LoadFrameInst (:bits32) %1: environment, [%VS9.u]: bits32
// CHECK-NEXT:  %38 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:        CondBranchInst %38: boolean, %BB10, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        BranchInst %BB11
// CHECK-NEXT:%BB10:
// CHECK-NEXT:        BranchInst %BB11
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  %42 = PhiInst (:bits32) 1: bits32, %BB10, 2: bits32, %BB9
// CHECK-NEXT:  %43 = UShrInst (:bits32) %37: bits32, %42: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %43: bits32, [%VS9.i]: bits32
// CHECK-NEXT:  %45 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %46 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:        CondBranchInst %46: boolean, %BB13, %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:        BranchInst %BB14
// CHECK-NEXT:%BB13:
// CHECK-NEXT:        BranchInst %BB14
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %50 = PhiInst (:bits32) -1: bits32, %BB13, 1: bits32, %BB12
// CHECK-NEXT:  %51 = SLessInst (:boolean) %45: bits32, %50: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %51: boolean, [%VS9.c]: boolean
// CHECK-NEXT:  %53 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %54 = LoadFrameInst (:boolean) %1: environment, [%VS9.c]: boolean
// CHECK-NEXT:        CondBranchInst %54: boolean, %BB16, %BB15
// CHECK-NEXT:%BB15:
// CHECK-NEXT:        BranchInst %BB17
// CHECK-NEXT:%BB16:
// CHECK-NEXT:        BranchInst %BB17
// CHECK-NEXT:%BB17:
// CHECK-NEXT:  %58 = PhiInst (:bits32) 3: bits32, %BB16, -5: bits32, %BB15
// CHECK-NEXT:  %59 = BMulInst (:bits32) %53: bits32, %58: bits32
// CHECK-NEXT:  %60 = BOrInst (:bits32) %59: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %60: bits32, [%VS9.i]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
