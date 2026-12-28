/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=main -typed -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermes -Xdump-functions=main -typed -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

return function main(x: number[]) {
  for (const i of x) {
    if (i === 0) break;
    if (i === 1) continue;
    print(i);
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: function((array(number)) => any)]

// CHECK:scope %VS1 [x: array(number), i: number]

// CHECK:function main(x: array(number)): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(number)) %x: array(number)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(number), [%VS1.x]: array(number)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.i]: number
// CHECK-NEXT:  %5 = LoadFrameInst (:array(number)) %1: environment, [%VS1.x]: array(number)
// CHECK-NEXT:  %6 = AllocStackInst (:number) $?anon_0_forOfIndex: any
// CHECK-NEXT:       StoreStackInst 0: uint31, %6: number
// CHECK-NEXT:  %8 = LoadStackInst (:number) %6: number
// CHECK-NEXT:  %9 = FastArrayLengthInst (:uint32) %5: array(number)
// CHECK-NEXT:  %10 = FLessThanInst (:boolean) %8: number, %9: uint32
// CHECK-NEXT:        CondBranchInst %10: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %12 = LoadStackInst (:number) %6: number
// CHECK-NEXT:  %13 = FastArrayLoadInst (:number) %5: array(number), %12: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: number, [%VS1.i]: number
// CHECK-NEXT:  %15 = LoadFrameInst (:number) %1: environment, [%VS1.i]: number
// CHECK-NEXT:  %16 = BinaryStrictlyEqualInst (:boolean) %15: number, 0: uint31
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB5, %BB6
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %19 = LoadStackInst (:number) %6: number
// CHECK-NEXT:  %20 = FastArrayLengthInst (:uint32) %5: array(number)
// CHECK-NEXT:  %21 = FLessThanInst (:boolean) %19: number, %20: uint32
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %23 = LoadStackInst (:number) %6: number
// CHECK-NEXT:  %24 = FAddInst (:number) %23: number, 1: uint31
// CHECK-NEXT:        StoreStackInst %24: number, %6: number
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB6:
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %29 = LoadFrameInst (:number) %1: environment, [%VS1.i]: number
// CHECK-NEXT:  %30 = BinaryStrictlyEqualInst (:boolean) %29: number, 1: uint31
// CHECK-NEXT:        CondBranchInst %30: boolean, %BB8, %BB9
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        BranchInst %BB10
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %34 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %35 = LoadFrameInst (:number) %1: environment, [%VS1.i]: number
// CHECK-NEXT:  %36 = CallInst (:any) %34: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %35: number
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:function_end
