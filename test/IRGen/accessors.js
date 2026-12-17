/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -dump-ir %s -O0 | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermesc -hermes-parser -dump-ir %s -O

var x = {
    1: 10,
    get a() { return "a" },
    get 1() { return 20; },
    b: 11,
    set 1(x) {},
    get 1() { return 21; },
    b: 12,
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [?obj: object]

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "x": string
// CHECK-NEXT:  %2 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %2: any
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: object, [%VS0.?obj]: object
// CHECK-NEXT:       DefineOwnPropertyInst null: null, %4: object, "1": string, true: boolean
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %"get a"(): functionCode(untyped)
// CHECK-NEXT:       DefineOwnGetterSetterInst %7: untypedFunction, undefined: undefined, %4: object, "a": string, true: boolean
// CHECK-NEXT:  %9 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %"get 1"(): functionCode(untyped)
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %"set 1"(): functionCode(untyped)
// CHECK-NEXT:        DefineOwnGetterSetterInst %9: untypedFunction, %10: untypedFunction, %4: object, "1": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst null: null, %4: object, "b": string, true: boolean
// CHECK-NEXT:        DefineOwnPropertyInst 12: number, %4: object, "b": string, true: boolean
// CHECK-NEXT:        StorePropertyLooseInst %4: object, globalObject: object, "x": string
// CHECK-NEXT:  %15 = LoadStackInst (:any) %2: any
// CHECK-NEXT:        ReturnInst %15: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 []

// CHECK:function "get a"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       ReturnInst "a": string
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function "get 1"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       ReturnInst 21: number
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [x: any]

// CHECK:function "set 1"(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS3.x]: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
