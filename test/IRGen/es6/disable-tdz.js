/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 --test262 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %shermes -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHKDIS %s

function check1() {
    glob = function inner() {
        ++x;
        return y;
    }
    return x + y;
    let x = 10;
    const y = 1;
    return x + y;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "check1": string
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %check1(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %2: untypedFunction, globalObject: object, "check1": string
// CHECK-NEXT:  %4 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %4: any
// CHECK-NEXT:  %6 = LoadStackInst (:any) %4: any
// CHECK-NEXT:       ReturnInst %6: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [x: any|empty, y: any|empty, inner: any]

// CHECK:function check1(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, empty: empty, [%VS1.x]: any|empty
// CHECK-NEXT:       StoreFrameInst %1: environment, empty: empty, [%VS1.y]: any|empty
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %inner(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: untypedFunction, [%VS1.inner]: any
// CHECK-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "glob": string
// CHECK-NEXT:  %7 = ThrowIfInst (:any) empty: empty, type(empty)
// CHECK-NEXT:  %8 = ThrowIfInst (:any) empty: empty, type(empty)
// CHECK-NEXT:  %9 = BinaryAddInst (:any) %7: any, %8: any
// CHECK-NEXT:        ReturnInst %9: any
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function inner(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:any|empty) %0: environment, [%VS1.x]: any|empty
// CHECK-NEXT:  %3 = ThrowIfInst (:any) %2: any|empty, type(empty)
// CHECK-NEXT:  %4 = UnaryIncInst (:number|bigint) %3: any
// CHECK-NEXT:  %5 = LoadFrameInst (:any|empty) %0: environment, [%VS1.x]: any|empty
// CHECK-NEXT:  %6 = ThrowIfInst (:any) %5: any|empty, type(empty)
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: number|bigint, [%VS1.x]: any|empty
// CHECK-NEXT:  %8 = LoadFrameInst (:any|empty) %0: environment, [%VS1.y]: any|empty
// CHECK-NEXT:  %9 = ThrowIfInst (:any) %8: any|empty, type(empty)
// CHECK-NEXT:        ReturnInst %9: any
// CHECK-NEXT:function_end

// CHKDIS:scope %VS0 []

// CHKDIS:function global(): any
// CHKDIS-NEXT:%BB0:
// CHKDIS-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHKDIS-NEXT:       DeclareGlobalVarInst "check1": string
// CHKDIS-NEXT:  %2 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %check1(): functionCode(untyped)
// CHKDIS-NEXT:       StorePropertyLooseInst %2: untypedFunction, globalObject: object, "check1": string
// CHKDIS-NEXT:  %4 = AllocStackInst (:any) $?anon_0_ret: any
// CHKDIS-NEXT:       StoreStackInst undefined: undefined, %4: any
// CHKDIS-NEXT:  %6 = LoadStackInst (:any) %4: any
// CHKDIS-NEXT:       ReturnInst %6: any
// CHKDIS-NEXT:function_end

// CHKDIS:scope %VS1 [x: any, y: any, inner: any]

// CHKDIS:function check1(): any
// CHKDIS-NEXT:%BB0:
// CHKDIS-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHKDIS-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHKDIS-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS1.x]: any
// CHKDIS-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS1.y]: any
// CHKDIS-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %inner(): functionCode(untyped)
// CHKDIS-NEXT:       StoreFrameInst %1: environment, %4: untypedFunction, [%VS1.inner]: any
// CHKDIS-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "glob": string
// CHKDIS-NEXT:  %7 = LoadFrameInst (:any) %1: environment, [%VS1.x]: any
// CHKDIS-NEXT:  %8 = LoadFrameInst (:any) %1: environment, [%VS1.y]: any
// CHKDIS-NEXT:  %9 = BinaryAddInst (:any) %7: any, %8: any
// CHKDIS-NEXT:        ReturnInst %9: any
// CHKDIS-NEXT:function_end

// CHKDIS:scope %VS2 []

// CHKDIS:function inner(): any
// CHKDIS-NEXT:%BB0:
// CHKDIS-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHKDIS-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHKDIS-NEXT:  %2 = LoadFrameInst (:any) %0: environment, [%VS1.x]: any
// CHKDIS-NEXT:  %3 = UnaryIncInst (:number|bigint) %2: any
// CHKDIS-NEXT:       StoreFrameInst %0: environment, %3: number|bigint, [%VS1.x]: any
// CHKDIS-NEXT:  %5 = LoadFrameInst (:any) %0: environment, [%VS1.y]: any
// CHKDIS-NEXT:       ReturnInst %5: any
// CHKDIS-NEXT:function_end
