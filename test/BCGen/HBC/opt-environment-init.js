/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermesc -O -dump-lir %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHKLIR %s
//
// Test optimizing out of unnecessary store undefined into a freshly created
// environment

function foo(o) {
    var cnt = 0;
    var flag, flag1;
    var flag2;
    o();
    // This assignment shouldn't be optimized out.
    flag2 = undefined;
    return function () {
        flag = flag || true;
        flag1 = flag1 || 1;
        flag2 = flag2 || 2;
        return ++cnt;
    }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "foo": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %foo(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %1: untypedFunction, globalObject: object, "foo": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [cnt: number, flag: undefined|boolean, flag1: undefined|uint31, flag2: undefined|uint31]

// CHECK:function foo(o: any): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %o: any
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.flag]: undefined|boolean
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.flag1]: undefined|uint31
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.flag2]: undefined|uint31
// CHECK-NEXT:       StoreFrameInst %0: environment, 0: uint31, [%VS0.cnt]: number
// CHECK-NEXT:  %6 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.flag2]: undefined|uint31
// CHECK-NEXT:  %8 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %8: untypedFunction
// CHECK-NEXT:function_end

// CHECK:function ""(): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:undefined|boolean) %0: environment, [%VS0.flag]: undefined|boolean
// CHECK-NEXT:       CondBranchInst %1: undefined|boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %4 = PhiInst (:undefined|boolean) %1: undefined|boolean, %BB0, true: boolean, %BB1
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: undefined|boolean, [%VS0.flag]: undefined|boolean
// CHECK-NEXT:  %6 = LoadFrameInst (:undefined|uint31) %0: environment, [%VS0.flag1]: undefined|uint31
// CHECK-NEXT:       CondBranchInst %6: undefined|uint31, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:       BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %9 = PhiInst (:undefined|uint31) %6: undefined|uint31, %BB2, 1: uint31, %BB3
// CHECK-NEXT:        StoreFrameInst %0: environment, %9: undefined|uint31, [%VS0.flag1]: undefined|uint31
// CHECK-NEXT:  %11 = LoadFrameInst (:undefined|uint31) %0: environment, [%VS0.flag2]: undefined|uint31
// CHECK-NEXT:        CondBranchInst %11: undefined|uint31, %BB6, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %14 = PhiInst (:undefined|uint31) %11: undefined|uint31, %BB4, 2: uint31, %BB5
// CHECK-NEXT:        StoreFrameInst %0: environment, %14: undefined|uint31, [%VS0.flag2]: undefined|uint31
// CHECK-NEXT:  %16 = LoadFrameInst (:number) %0: environment, [%VS0.cnt]: number
// CHECK-NEXT:  %17 = FAddInst (:number) %16: number, 1: uint31
// CHECK-NEXT:        StoreFrameInst %0: environment, %17: number, [%VS0.cnt]: number
// CHECK-NEXT:        ReturnInst %17: number
// CHECK-NEXT:function_end

// CHKLIR:function global(): undefined
// CHKLIR-NEXT:%BB0:
// CHKLIR-NEXT:       DeclareGlobalVarInst "foo": string
// CHKLIR-NEXT:  %1 = LIRGetGlobalObjectInst (:object)
// CHKLIR-NEXT:  %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKLIR-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %2: undefined, empty: any, %foo(): functionCode(untyped)
// CHKLIR-NEXT:       StorePropertyLooseInst %3: untypedFunction, %1: object, "foo": string
// CHKLIR-NEXT:       ReturnInst %2: undefined
// CHKLIR-NEXT:function_end

// CHKLIR:scope %VS0 [cnt: number, flag: undefined|boolean, flag1: undefined|uint31, flag2: undefined|uint31]

// CHKLIR:function foo(o: any): untypedFunction
// CHKLIR-NEXT:%BB0:
// CHKLIR-NEXT:  %0 = HBCCreateFunctionEnvironmentInst (:environment) %VS0: any, %parentScope: environment
// CHKLIR-NEXT:  %1 = LIRLoadConstInst (:uint31) 0: uint31
// CHKLIR-NEXT:       StoreFrameInst %0: environment, %1: uint31, [%VS0.cnt]: number
// CHKLIR-NEXT:  %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKLIR-NEXT:  %4 = LoadParamInst (:any) %o: any
// CHKLIR-NEXT:  %5 = HBCCallNInst (:any) %4: any, empty: any, false: boolean, empty: any, undefined: undefined, %3: undefined
// CHKLIR-NEXT:       StoreFrameInst %0: environment, %3: undefined, [%VS0.flag2]: undefined|uint31
// CHKLIR-NEXT:  %7 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHKLIR-NEXT:       ReturnInst %7: untypedFunction
// CHKLIR-NEXT:function_end

// CHKLIR:function ""(): number
// CHKLIR-NEXT:%BB0:
// CHKLIR-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHKLIR-NEXT:  %1 = LoadFrameInst (:undefined|boolean) %0: environment, [%VS0.flag]: undefined|boolean
// CHKLIR-NEXT:       CondBranchInst %1: undefined|boolean, %BB2, %BB1
// CHKLIR-NEXT:%BB1:
// CHKLIR-NEXT:  %3 = LIRLoadConstInst (:boolean) true: boolean
// CHKLIR-NEXT:       BranchInst %BB2
// CHKLIR-NEXT:%BB2:
// CHKLIR-NEXT:  %5 = PhiInst (:undefined|boolean) %1: undefined|boolean, %BB0, %3: boolean, %BB1
// CHKLIR-NEXT:       StoreFrameInst %0: environment, %5: undefined|boolean, [%VS0.flag]: undefined|boolean
// CHKLIR-NEXT:  %7 = LoadFrameInst (:undefined|uint31) %0: environment, [%VS0.flag1]: undefined|uint31
// CHKLIR-NEXT:       CondBranchInst %7: undefined|uint31, %BB4, %BB3
// CHKLIR-NEXT:%BB3:
// CHKLIR-NEXT:  %9 = LIRLoadConstInst (:uint31) 1: uint31
// CHKLIR-NEXT:        BranchInst %BB4
// CHKLIR-NEXT:%BB4:
// CHKLIR-NEXT:  %11 = PhiInst (:undefined|uint31) %7: undefined|uint31, %BB2, %9: uint31, %BB3
// CHKLIR-NEXT:        StoreFrameInst %0: environment, %11: undefined|uint31, [%VS0.flag1]: undefined|uint31
// CHKLIR-NEXT:  %13 = LoadFrameInst (:undefined|uint31) %0: environment, [%VS0.flag2]: undefined|uint31
// CHKLIR-NEXT:        CondBranchInst %13: undefined|uint31, %BB6, %BB5
// CHKLIR-NEXT:%BB5:
// CHKLIR-NEXT:  %15 = LIRLoadConstInst (:uint31) 2: uint31
// CHKLIR-NEXT:        BranchInst %BB6
// CHKLIR-NEXT:%BB6:
// CHKLIR-NEXT:  %17 = PhiInst (:undefined|uint31) %13: undefined|uint31, %BB4, %15: uint31, %BB5
// CHKLIR-NEXT:        StoreFrameInst %0: environment, %17: undefined|uint31, [%VS0.flag2]: undefined|uint31
// CHKLIR-NEXT:  %19 = LoadFrameInst (:number) %0: environment, [%VS0.cnt]: number
// CHKLIR-NEXT:  %20 = LIRLoadConstInst (:uint31) 1: uint31
// CHKLIR-NEXT:  %21 = FAddInst (:number) %19: number, %20: uint31
// CHKLIR-NEXT:        StoreFrameInst %0: environment, %21: number, [%VS0.cnt]: number
// CHKLIR-NEXT:        ReturnInst %21: number
// CHKLIR-NEXT:function_end
