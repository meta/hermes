/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -target=HBC -dump-lir %s | %FileCheckOrRegen --match-full-lines %s

function foo() {
    return {a: 1, "10": 2, 11: 3, "999999999999999999999999": 4, ['42']: 5};
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "foo": string
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %foo(): functionCode(untyped)
// CHECK-NEXT:  %3 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:       StorePropertyLooseInst %2: untypedFunction, %3: object, "foo": string
// CHECK-NEXT:  %5 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:  %6 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:       StoreStackInst %6: undefined, %5: any
// CHECK-NEXT:  %8 = LoadStackInst (:any) %5: any
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 []

// CHECK:function foo(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %3 = LIRLoadConstInst (:uint31) 1: uint31
// CHECK-NEXT:       DefineOwnPropertyInst %3: uint31, %2: object, "a": string, true: boolean
// CHECK-NEXT:  %5 = LIRLoadConstInst (:uint31) 2: uint31
// CHECK-NEXT:       DefineOwnPropertyInst %5: uint31, %2: object, 10: uint31, true: boolean
// CHECK-NEXT:  %7 = LIRLoadConstInst (:uint31) 3: uint31
// CHECK-NEXT:       DefineOwnPropertyInst %7: uint31, %2: object, 11: uint31, true: boolean
// CHECK-NEXT:  %9 = LIRLoadConstInst (:uint31) 4: uint31
// CHECK-NEXT:        DefineOwnPropertyInst %9: uint31, %2: object, "999999999999999999999999": string, true: boolean
// CHECK-NEXT:  %11 = LIRLoadConstInst (:uint31) 5: uint31
// CHECK-NEXT:        DefineOwnPropertyInst %11: uint31, %2: object, 42: uint31, true: boolean
// CHECK-NEXT:        ReturnInst %2: object
// CHECK-NEXT:function_end
