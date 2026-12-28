/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=f1,f2,f3,f4,f5,f6 -Werror -typed -dump-ir -O0 %s | %FileCheckOrRegen %s --match-full-lines

// Ensure that the type of the lvalue load is correct and the type of the whole
// expression is correct.

function f1(n: number): number {
    return ++n;
}
function f2(n: number): number {
    return n++;
}
function f3(n: any): any {
    return ++n;
}
function f4(n: any): any {
    return n++;
}
function f5(n: number): number {
    return n += 10;
}
function f6(n: number, a: any): number {
    return n += a;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, f1: function((number) => number), f2: function((number) => number), f3: function((any=) => any), f4: function((any=) => any), f5: function((number) => number), f6: function((number, any=) => number)]

// CHECK:scope %VS1 [n: number]

// CHECK:function f1(n: number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS1.n]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS1.n]: number
// CHECK-NEXT:  %5 = UnaryIncInst (:number) %4: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS1.n]: number
// CHECK-NEXT:       ReturnInst %5: number
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [n: number]

// CHECK:function f2(n: number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS2.n]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS2.n]: number
// CHECK-NEXT:  %5 = UnaryIncInst (:number) %4: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS2.n]: number
// CHECK-NEXT:       ReturnInst %4: number
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [n: any]

// CHECK:function f3(n: any): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %n: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS3.n]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS3.n]: any
// CHECK-NEXT:  %5 = UnaryIncInst (:number|bigint) %4: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number|bigint, [%VS3.n]: any
// CHECK-NEXT:       ReturnInst %5: number|bigint
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [n: any]

// CHECK:function f4(n: any): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %n: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS4.n]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS4.n]: any
// CHECK-NEXT:  %5 = AsNumericInst (:number|bigint) %4: any
// CHECK-NEXT:  %6 = UnaryIncInst (:number|bigint) %5: number|bigint
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: number|bigint, [%VS4.n]: any
// CHECK-NEXT:       ReturnInst %5: number|bigint
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [n: number]

// CHECK:function f5(n: number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS5.n]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS5.n]: number
// CHECK-NEXT:  %5 = BinaryAddInst (:any) %4: number, 10: uint31
// CHECK-NEXT:  %6 = CheckedTypeCastInst (:number) %5: any, type(number)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: number, [%VS5.n]: number
// CHECK-NEXT:       ReturnInst %6: number
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [n: number, a: any]

// CHECK:function f6(n: number, a: any): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS6.n]: number
// CHECK-NEXT:  %4 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: any, [%VS6.a]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:number) %1: environment, [%VS6.n]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:any) %1: environment, [%VS6.a]: any
// CHECK-NEXT:  %8 = BinaryAddInst (:any) %6: number, %7: any
// CHECK-NEXT:  %9 = CheckedTypeCastInst (:number) %8: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: number, [%VS6.n]: number
// CHECK-NEXT:        ReturnInst %9: number
// CHECK-NEXT:function_end
