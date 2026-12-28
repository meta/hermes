/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// The key of a super[key] store is evaluated before LoadParentNoTrapsInst.

var obj = {
  assign(key) {
    super[key()] = 1;
  },
  compound(key) {
    super[key()] += 1;
  },
  destructuring(key) {
    [super[key()]] = [1];
  },
};

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [?obj: object]

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "obj": string
// CHECK-NEXT:  %2 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %2: any
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: object, [%VS0.?obj]: object
// CHECK-NEXT:  %6 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %assign(): functionCode(untyped)
// CHECK-NEXT:       DefineOwnPropertyInst %6: untypedFunction, %4: object, "assign": string, true: boolean
// CHECK-NEXT:  %8 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %compound(): functionCode(untyped)
// CHECK-NEXT:       DefineOwnPropertyInst %8: untypedFunction, %4: object, "compound": string, true: boolean
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %destructuring(): functionCode(untyped)
// CHECK-NEXT:        DefineOwnPropertyInst %10: untypedFunction, %4: object, "destructuring": string, true: boolean
// CHECK-NEXT:        StorePropertyLooseInst %4: object, globalObject: object, "obj": string
// CHECK-NEXT:  %13 = LoadStackInst (:any) %2: any
// CHECK-NEXT:        ReturnInst %13: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [key: any]

// CHECK:method assign(key: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS1: any, %2: environment
// CHECK-NEXT:  %4 = LoadParamInst (:any) %key: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %4: any, [%VS1.key]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %3: environment, [%VS1.key]: any
// CHECK-NEXT:  %7 = CallInst (:any) %6: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %8 = LoadFrameInst (:object) %2: environment, [%VS0.?obj]: object
// CHECK-NEXT:  %9 = LoadParentNoTrapsInst (:null|object) %8: object
// CHECK-NEXT:        StorePropertyWithReceiverInst 1: number, %9: null|object, %7: any, %1: object, false: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [key: any]

// CHECK:method compound(key: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS2: any, %2: environment
// CHECK-NEXT:  %4 = LoadParamInst (:any) %key: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %4: any, [%VS2.key]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %3: environment, [%VS2.key]: any
// CHECK-NEXT:  %7 = CallInst (:any) %6: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %8 = LoadFrameInst (:object) %2: environment, [%VS0.?obj]: object
// CHECK-NEXT:  %9 = LoadParentNoTrapsInst (:null|object) %8: object
// CHECK-NEXT:  %10 = LoadPropertyWithReceiverInst (:any) %9: null|object, %7: any, %1: object
// CHECK-NEXT:  %11 = BinaryAddInst (:any) %10: any, 1: number
// CHECK-NEXT:        StorePropertyWithReceiverInst %11: any, %9: null|object, %7: any, %1: object, false: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [key: any]

// CHECK:method destructuring(key: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS3: any, %2: environment
// CHECK-NEXT:  %4 = LoadParamInst (:any) %key: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %4: any, [%VS3.key]: any
// CHECK-NEXT:  %6 = AllocArrayInst (:object) 1: number, 1: number
// CHECK-NEXT:  %7 = AllocStackInst (:any) $?anon_0_iter: any
// CHECK-NEXT:  %8 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %6: object, %8: any
// CHECK-NEXT:  %10 = IteratorBeginInst (:any) %8: any
// CHECK-NEXT:        StoreStackInst %10: any, %7: any
// CHECK-NEXT:  %12 = AllocStackInst (:any) $?anon_2_iterValue: any
// CHECK-NEXT:  %13 = AllocStackInst (:any) $?anon_3_exc: any
// CHECK-NEXT:        TryStartInst %BB2, %BB4
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %15 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %16 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %17 = IteratorCloseInst (:any) %15: any, %16: any, true: boolean
// CHECK-NEXT:  %18 = LoadStackInst (:any) %13: any
// CHECK-NEXT:        ThrowInst %18: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %20 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %20: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %23 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %24 = IteratorNextInst (:any) %7: any, %23: any
// CHECK-NEXT:        StoreStackInst %24: any, %12: any
// CHECK-NEXT:        TryStartInst %BB6, %BB8
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %27 = LoadFrameInst (:any) %3: environment, [%VS3.key]: any
// CHECK-NEXT:  %28 = CallInst (:any) %27: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %29 = LoadFrameInst (:object) %2: environment, [%VS0.?obj]: object
// CHECK-NEXT:  %30 = LoadParentNoTrapsInst (:null|object) %29: object
// CHECK-NEXT:        TryEndInst %BB2, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %33 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %33: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %36 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %37 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %38 = IteratorCloseInst (:any) %36: any, %37: any, false: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %40 = LoadStackInst (:any) %12: any
// CHECK-NEXT:        StorePropertyWithReceiverInst %40: any, %30: null|object, %28: any, %1: object, false: boolean
// CHECK-NEXT:        TryEndInst %BB6, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:function_end
