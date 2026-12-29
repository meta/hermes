/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermesc -typed -fno-std-globals -Og -dump-ir %s | %FileCheck --check-prefix=ON %s
// RUN: %hermesc -typed -fno-std-globals -O -dump-ir %s | %FileCheck --check-prefix=OFF %s
// RUN: %hermesc -typed -fno-std-globals -O0 -Xcheck-integer-overflow=0 -dump-ir %s | %FileCheck --check-prefix=OFF %s
// RUN: %hermesc -typed -fno-std-globals -O -Xcheck-integer-overflow -dump-ir %s | %FileCheck --check-prefix=ON %s
// RUN: %shermes -typed -fno-std-globals -O0 -dump-ir %s | %FileCheck --check-prefix=ON %s
// RUN: %shermes -typed -fno-std-globals -Og -dump-ir %s | %FileCheck --check-prefix=ON %s
// RUN: %shermes -typed -fno-std-globals -Os -dump-ir %s | %FileCheck --check-prefix=OFF %s
// RUN: %shermes -typed -fno-std-globals -O -dump-ir %s | %FileCheck --check-prefix=OFF %s
// RUN: %shermes -typed -fno-std-globals -O0 -Xcheck-integer-overflow=0 -dump-ir %s | %FileCheck --check-prefix=OFF %s
// RUN: %shermes -typed -fno-std-globals -O -Xcheck-integer-overflow -dump-ir %s | %FileCheck --check-prefix=ON %s

// Arithmetic on i32 and u32 is checked for overflow without optimization, and
// wraps with it, unless -Xcheck-integer-overflow says something else. Each
// operation in a chain is checked, and x += y and x++ before the store.

'use strict';

(function () {

function arithmetic(i: i32, j: i32, u: u32, v: u32): void {
  'noinline';
  print(i + j - 5, u * v, -i);
}

function stores(i: i32, u: u32, o: {x: u32}): void {
  'noinline';
  i += 5;
  print(u--);
  ++o.x;
  print(i, u);
}

// These cannot overflow.
function unchecked(i: i32, u: u32): void {
  'noinline';
  print(u % 7, i < 5, i >>> 1, ~i);
}

arithmetic(print(), print(), print(), print());
stores(print(), print(), {x: 5});
unchecked(print(), print());
})();

// ON: ThrowTypeErrorInst "Integer overflow"
// OFF-NOT: Integer overflow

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

// CHECK:scope %VS2 [arithmetic: function((int32, int32, uint32, uint32) => undefined), stores: function((int32, uint32, exactObject(x: uint32)) => undefined), unchecked: function((int32, uint32) => undefined)]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = CreateFunctionInst (:function((int32, int32, uint32, uint32) => undefined)) %1: environment, %VS2: any, %arithmetic(): functionCode((int32, int32, uint32, uint32) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: function((int32, int32, uint32, uint32) => undefined), [%VS2.arithmetic]: function((int32, int32, uint32, uint32) => undefined)
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((int32, uint32, exactObject(x: uint32)) => undefined)) %1: environment, %VS2: any, %stores(): functionCode((int32, uint32, exactObject(x: uint32)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((int32, uint32, exactObject(x: uint32)) => undefined), [%VS2.stores]: function((int32, uint32, exactObject(x: uint32)) => undefined)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((int32, uint32) => undefined)) %1: environment, %VS2: any, %unchecked(): functionCode((int32, uint32) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((int32, uint32) => undefined), [%VS2.unchecked]: function((int32, uint32) => undefined)
// CHECK-NEXT:  %8 = LoadFrameInst (:function((int32, int32, uint32, uint32) => undefined)) %1: environment, [%VS2.arithmetic]: function((int32, int32, uint32, uint32) => undefined)
// CHECK-NEXT:  %9 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %10 = CallInst (:any) %9: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:number) %10: any, type(number)
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: number
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:  %14 = FNotEqualInst (:boolean) %13: int32, %11: number
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %17 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %18 = CallInst (:any) %17: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %19 = CheckedTypeCastInst (:number) %18: any, type(number)
// CHECK-NEXT:  %20 = NumberToBitsInst (:bits32) %19: number
// CHECK-NEXT:  %21 = SBitsToNumberInst (:int32) %20: bits32
// CHECK-NEXT:  %22 = FNotEqualInst (:boolean) %21: int32, %19: number
// CHECK-NEXT:        CondBranchInst %22: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %25 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %26 = CallInst (:any) %25: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %27 = CheckedTypeCastInst (:number) %26: any, type(number)
// CHECK-NEXT:  %28 = NumberToBitsInst (:bits32) %27: number
// CHECK-NEXT:  %29 = UBitsToNumberInst (:uint32) %28: bits32
// CHECK-NEXT:  %30 = FNotEqualInst (:boolean) %29: uint32, %27: number
// CHECK-NEXT:        CondBranchInst %30: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %33 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %34 = CallInst (:any) %33: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %35 = CheckedTypeCastInst (:number) %34: any, type(number)
// CHECK-NEXT:  %36 = NumberToBitsInst (:bits32) %35: number
// CHECK-NEXT:  %37 = UBitsToNumberInst (:uint32) %36: bits32
// CHECK-NEXT:  %38 = FNotEqualInst (:boolean) %37: uint32, %35: number
// CHECK-NEXT:        CondBranchInst %38: boolean, %BB7, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %41 = CallInst [njsf] (:undefined) %8: function((int32, int32, uint32, uint32) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %13: int32, %21: int32, %29: uint32, %37: uint32
// CHECK-NEXT:  %42 = LoadFrameInst (:function((int32, uint32, exactObject(x: uint32)) => undefined)) %1: environment, [%VS2.stores]: function((int32, uint32, exactObject(x: uint32)) => undefined)
// CHECK-NEXT:  %43 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %44 = CallInst (:any) %43: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %45 = CheckedTypeCastInst (:number) %44: any, type(number)
// CHECK-NEXT:  %46 = NumberToBitsInst (:bits32) %45: number
// CHECK-NEXT:  %47 = SBitsToNumberInst (:int32) %46: bits32
// CHECK-NEXT:  %48 = FNotEqualInst (:boolean) %47: int32, %45: number
// CHECK-NEXT:        CondBranchInst %48: boolean, %BB9, %BB10
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %51 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %52 = CallInst (:any) %51: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %53 = CheckedTypeCastInst (:number) %52: any, type(number)
// CHECK-NEXT:  %54 = NumberToBitsInst (:bits32) %53: number
// CHECK-NEXT:  %55 = UBitsToNumberInst (:uint32) %54: bits32
// CHECK-NEXT:  %56 = FNotEqualInst (:boolean) %55: uint32, %53: number
// CHECK-NEXT:        CondBranchInst %56: boolean, %BB11, %BB12
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %59 = AllocTypedObjectInst (:object) empty: any, "x": string, 5: uint31
// CHECK-NEXT:  %60 = UnionNarrowTrustedInst (:exactObject(x: uint32)) %59: object
// CHECK-NEXT:  %61 = CallInst [njsf] (:undefined) %42: function((int32, uint32, exactObject(x: uint32)) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %47: int32, %55: uint32, %60: exactObject(x: uint32)
// CHECK-NEXT:  %62 = LoadFrameInst (:function((int32, uint32) => undefined)) %1: environment, [%VS2.unchecked]: function((int32, uint32) => undefined)
// CHECK-NEXT:  %63 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %64 = CallInst (:any) %63: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %65 = CheckedTypeCastInst (:number) %64: any, type(number)
// CHECK-NEXT:  %66 = NumberToBitsInst (:bits32) %65: number
// CHECK-NEXT:  %67 = SBitsToNumberInst (:int32) %66: bits32
// CHECK-NEXT:  %68 = FNotEqualInst (:boolean) %67: int32, %65: number
// CHECK-NEXT:        CondBranchInst %68: boolean, %BB13, %BB14
// CHECK-NEXT:%BB13:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %71 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %72 = CallInst (:any) %71: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %73 = CheckedTypeCastInst (:number) %72: any, type(number)
// CHECK-NEXT:  %74 = NumberToBitsInst (:bits32) %73: number
// CHECK-NEXT:  %75 = UBitsToNumberInst (:uint32) %74: bits32
// CHECK-NEXT:  %76 = FNotEqualInst (:boolean) %75: uint32, %73: number
// CHECK-NEXT:        CondBranchInst %76: boolean, %BB15, %BB16
// CHECK-NEXT:%BB15:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %79 = CallInst [njsf] (:undefined) %62: function((int32, uint32) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %67: int32, %75: uint32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [i: bits32, j: bits32, u: bits32, v: bits32]

// CHECK:function arithmetic(i: int32, j: int32, u: uint32, v: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %j: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS3.j]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS3.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:uint32) %v: uint32
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS3.v]: bits32
// CHECK-NEXT:  %14 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %15 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %16 = LoadFrameInst (:bits32) %1: environment, [%VS3.j]: bits32
// CHECK-NEXT:  %17 = BAddInst (:bits32) %15: bits32, %16: bits32
// CHECK-NEXT:  %18 = SBitsToNumberInst (:int32) %15: bits32
// CHECK-NEXT:  %19 = SBitsToNumberInst (:int32) %16: bits32
// CHECK-NEXT:  %20 = FAddInst (:number) %18: int32, %19: int32
// CHECK-NEXT:  %21 = SBitsToNumberInst (:int32) %17: bits32
// CHECK-NEXT:  %22 = FNotEqualInst (:boolean) %21: int32, %20: number
// CHECK-NEXT:        CondBranchInst %22: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %25 = BSubInst (:bits32) %17: bits32, 5: bits32
// CHECK-NEXT:  %26 = SBitsToNumberInst (:int32) %17: bits32
// CHECK-NEXT:  %27 = FSubtractInst (:number) %26: int32, 5: uint31
// CHECK-NEXT:  %28 = SBitsToNumberInst (:int32) %25: bits32
// CHECK-NEXT:  %29 = FNotEqualInst (:boolean) %28: int32, %27: number
// CHECK-NEXT:        CondBranchInst %29: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %32 = SBitsToNumberInst (:int32) %25: bits32
// CHECK-NEXT:  %33 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS3.v]: bits32
// CHECK-NEXT:  %35 = BMulInst (:bits32) %33: bits32, %34: bits32
// CHECK-NEXT:  %36 = UBitsToNumberInst (:uint32) %33: bits32
// CHECK-NEXT:  %37 = UBitsToNumberInst (:uint32) %34: bits32
// CHECK-NEXT:  %38 = FMultiplyInst (:number) %36: uint32, %37: uint32
// CHECK-NEXT:  %39 = UBitsToNumberInst (:uint32) %35: bits32
// CHECK-NEXT:  %40 = FNotEqualInst (:boolean) %39: uint32, %38: number
// CHECK-NEXT:        CondBranchInst %40: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %43 = UBitsToNumberInst (:uint32) %35: bits32
// CHECK-NEXT:  %44 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %45 = BSubInst (:bits32) 0: bits32, %44: bits32
// CHECK-NEXT:  %46 = SBitsToNumberInst (:int32) %44: bits32
// CHECK-NEXT:  %47 = FNegate (:number) %46: int32
// CHECK-NEXT:  %48 = SBitsToNumberInst (:int32) %45: bits32
// CHECK-NEXT:  %49 = FNotEqualInst (:boolean) %48: int32, %47: number
// CHECK-NEXT:        CondBranchInst %49: boolean, %BB7, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %52 = SBitsToNumberInst (:int32) %45: bits32
// CHECK-NEXT:  %53 = CallInst (:any) %14: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %32: int32, %43: uint32, %52: int32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [i: bits32, u: bits32, o: exactObject(x: uint32)]

// CHECK:function stores(i: int32, u: uint32, o: exactObject(x: uint32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:exactObject(x: uint32)) %o: exactObject(x: uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: exactObject(x: uint32), [%VS4.o]: exactObject(x: uint32)
// CHECK-NEXT:  %10 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %11 = BAddInst (:bits32) %10: bits32, 5: bits32
// CHECK-NEXT:  %12 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:  %13 = FAddInst (:number) %12: int32, 5: uint31
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %11: bits32
// CHECK-NEXT:  %15 = FNotEqualInst (:boolean) %14: int32, %13: number
// CHECK-NEXT:        CondBranchInst %15: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %19 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %20 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %21 = BSubInst (:bits32) %20: bits32, 1: bits32
// CHECK-NEXT:  %22 = UBitsToNumberInst (:uint32) %20: bits32
// CHECK-NEXT:  %23 = FSubtractInst (:number) %22: uint32, 1: uint31
// CHECK-NEXT:  %24 = UBitsToNumberInst (:uint32) %21: bits32
// CHECK-NEXT:  %25 = FNotEqualInst (:boolean) %24: uint32, %23: number
// CHECK-NEXT:        CondBranchInst %25: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %29 = UBitsToNumberInst (:uint32) %20: bits32
// CHECK-NEXT:  %30 = CallInst (:any) %19: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %29: uint32
// CHECK-NEXT:  %31 = LoadFrameInst (:exactObject(x: uint32)) %1: environment, [%VS4.o]: exactObject(x: uint32)
// CHECK-NEXT:  %32 = PrLoadInst (:uint32) %31: exactObject(x: uint32), 0: uint31, "x": string
// CHECK-NEXT:  %33 = NumberToBitsInst (:bits32) %32: uint32
// CHECK-NEXT:  %34 = BAddInst (:bits32) %33: bits32, 1: bits32
// CHECK-NEXT:  %35 = FAddInst (:number) %32: uint32, 1: uint31
// CHECK-NEXT:  %36 = UBitsToNumberInst (:uint32) %34: bits32
// CHECK-NEXT:  %37 = FNotEqualInst (:boolean) %36: uint32, %35: number
// CHECK-NEXT:        CondBranchInst %37: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Integer overflow": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %40 = UBitsToNumberInst (:uint32) %34: bits32
// CHECK-NEXT:        PrStoreInst %40: uint32, %31: exactObject(x: uint32), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:  %42 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %43 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %44 = SBitsToNumberInst (:int32) %43: bits32
// CHECK-NEXT:  %45 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %46 = UBitsToNumberInst (:uint32) %45: bits32
// CHECK-NEXT:  %47 = CallInst (:any) %42: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %44: int32, %46: uint32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [i: bits32, u: bits32]

// CHECK:function unchecked(i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS5.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS5.u]: bits32
// CHECK-NEXT:  %8 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %9 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %10 = UModInst (:bits32) %9: bits32, 7: bits32
// CHECK-NEXT:  %11 = UBitsToNumberInst (:uint32) %10: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %13 = SLessInst (:boolean) %12: bits32, 5: bits32
// CHECK-NEXT:  %14 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %15 = UShrInst (:bits32) %14: bits32, 1: bits32
// CHECK-NEXT:  %16 = SBitsToNumberInst (:int32) %15: bits32
// CHECK-NEXT:  %17 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %18 = BXorInst (:bits32) %17: bits32, -1: bits32
// CHECK-NEXT:  %19 = SBitsToNumberInst (:int32) %18: bits32
// CHECK-NEXT:  %20 = CallInst (:any) %8: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %11: uint32, %13: boolean, %16: int32, %19: int32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
