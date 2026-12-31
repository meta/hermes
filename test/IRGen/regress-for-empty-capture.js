/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

for (const [] = []; ; class C {}) {
  break;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:scope %VS1 []

// CHECK:scope %VS2 [C: any, ?C.prototype: object, ?C: object]

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %1: any
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %4 = AllocArrayInst (:object) 0: uint31
// CHECK-NEXT:  %5 = AllocStackInst (:any) $?anon_1_iter: any
// CHECK-NEXT:  %6 = AllocStackInst (:any) $?anon_2_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %4: object, %6: any
// CHECK-NEXT:  %8 = IteratorBeginInst (:any) %6: any
// CHECK-NEXT:       StoreStackInst %8: any, %5: any
// CHECK-NEXT:  %10 = AllocStackInst (:any) $?anon_3_iterValue: any
// CHECK-NEXT:  %11 = LoadStackInst (:any) %5: any
// CHECK-NEXT:  %12 = LoadStackInst (:any) %6: any
// CHECK-NEXT:  %13 = IteratorCloseInst (:any) %11: any, %12: any, false: boolean
// CHECK-NEXT:  %14 = AllocStackInst (:boolean) $?anon_5_first: any
// CHECK-NEXT:        StoreStackInst true: boolean, %14: boolean
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %17 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %18 = LoadStackInst (:boolean) %14: boolean
// CHECK-NEXT:        CondBranchInst %18: boolean, %BB2, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %21 = CreateScopeInst (:environment) %VS2: any, %17: environment
// CHECK-NEXT:        StoreFrameInst %21: environment, undefined: undefined, [%VS2.C]: any
// CHECK-NEXT:  %23 = AllocStackInst (:object) $?anon_6_clsPrototype: any
// CHECK-NEXT:  %24 = CreateClassInst (:untypedFunction) %21: environment, %VS2: any, %C(): functionCode(untyped), empty: any, %23: object
// CHECK-NEXT:  %25 = LoadStackInst (:object) %23: object
// CHECK-NEXT:        StoreFrameInst %21: environment, %24: untypedFunction, [%VS2.C]: any
// CHECK-NEXT:        StoreFrameInst %21: environment, %24: untypedFunction, [%VS2.?C]: object
// CHECK-NEXT:        StoreFrameInst %21: environment, %25: object, [%VS2.?C.prototype]: object
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %31 = LoadStackInst (:any) %1: any
// CHECK-NEXT:        ReturnInst %31: any
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [this: object]

// CHECK:base constructor C(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %3 = LoadPropertyInst (:any) %2: object, "prototype": string
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) %3: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: object, [%VS3.this]: object
// CHECK-NEXT:  %6 = LoadFrameInst (:object) %1: environment, [%VS3.this]: object
// CHECK-NEXT:       ReturnInst %6: object
// CHECK-NEXT:function_end
