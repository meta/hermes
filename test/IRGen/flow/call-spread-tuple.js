/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -fno-std-globals -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

'use strict';

function f(a: number, b: string): void {}

// A tuple spread is expanded into one PrLoadInst per element, followed by an
// ordinary direct call. No array is allocated and no builtin is invoked.
function spread(t: [number, string]): void {
  f(...t);
}

// Mixed with an ordinary argument.
function mixed(t: [string]): void {
  f(1, ...t);
}

// An empty tuple still evaluates its source, but contributes no arguments.
function mk(): [] {
  return [];
}
function emptyTuple(t: [number, string]): void {
  f(...t, ...mk());
}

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

// CHECK:scope %VS1 [exports: any, f: function((number, string) => undefined), spread: function((tuple(number, string)) => undefined), mixed: function((tuple(string)) => undefined), mk: function(() => tuple()), emptyTuple: function((tuple(number, string)) => undefined)]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((number, string) => undefined)) %1: environment, %VS1: any, %f(): functionCode((number, string) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((number, string) => undefined), [%VS1.f]: function((number, string) => undefined)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((tuple(number, string)) => undefined)) %1: environment, %VS1: any, %spread(): functionCode((tuple(number, string)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((tuple(number, string)) => undefined), [%VS1.spread]: function((tuple(number, string)) => undefined)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((tuple(string)) => undefined)) %1: environment, %VS1: any, %mixed(): functionCode((tuple(string)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: function((tuple(string)) => undefined), [%VS1.mixed]: function((tuple(string)) => undefined)
// CHECK-NEXT:  %10 = CreateFunctionInst (:function(() => tuple())) %1: environment, %VS1: any, %mk(): functionCode(() => tuple())
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: function(() => tuple()), [%VS1.mk]: function(() => tuple())
// CHECK-NEXT:  %12 = CreateFunctionInst (:function((tuple(number, string)) => undefined)) %1: environment, %VS1: any, %emptyTuple(): functionCode((tuple(number, string)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: function((tuple(number, string)) => undefined), [%VS1.emptyTuple]: function((tuple(number, string)) => undefined)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [a: number, b: string]

// CHECK:function f(a: number, b: string): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %a: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS2.a]: number
// CHECK-NEXT:  %4 = LoadParamInst (:string) %b: string
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: string, [%VS2.b]: string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [t: tuple(number, string)]

// CHECK:function spread(t: tuple(number, string)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:tuple(number, string)) %t: tuple(number, string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: tuple(number, string), [%VS3.t]: tuple(number, string)
// CHECK-NEXT:  %4 = LoadFrameInst (:function((number, string) => undefined)) %0: environment, [%VS1.f]: function((number, string) => undefined)
// CHECK-NEXT:  %5 = LoadFrameInst (:tuple(number, string)) %1: environment, [%VS3.t]: tuple(number, string)
// CHECK-NEXT:  %6 = PrLoadInst (:number) %5: tuple(number, string), 0: uint31, "0": string
// CHECK-NEXT:  %7 = PrLoadInst (:string) %5: tuple(number, string), 1: uint31, "1": string
// CHECK-NEXT:  %8 = CallInst [njsf] (:undefined) %4: function((number, string) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: number, %7: string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [t: tuple(string)]

// CHECK:function mixed(t: tuple(string)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:tuple(string)) %t: tuple(string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: tuple(string), [%VS4.t]: tuple(string)
// CHECK-NEXT:  %4 = LoadFrameInst (:function((number, string) => undefined)) %0: environment, [%VS1.f]: function((number, string) => undefined)
// CHECK-NEXT:  %5 = LoadFrameInst (:tuple(string)) %1: environment, [%VS4.t]: tuple(string)
// CHECK-NEXT:  %6 = PrLoadInst (:string) %5: tuple(string), 0: uint31, "0": string
// CHECK-NEXT:  %7 = CallInst [njsf] (:undefined) %4: function((number, string) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: uint31, %6: string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 []

// CHECK:function mk(): tuple() [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %3 = UnionNarrowTrustedInst (:tuple()) %2: object
// CHECK-NEXT:       ReturnInst %3: tuple()
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [t: tuple(number, string)]

// CHECK:function emptyTuple(t: tuple(number, string)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:tuple(number, string)) %t: tuple(number, string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: tuple(number, string), [%VS6.t]: tuple(number, string)
// CHECK-NEXT:  %4 = LoadFrameInst (:function((number, string) => undefined)) %0: environment, [%VS1.f]: function((number, string) => undefined)
// CHECK-NEXT:  %5 = LoadFrameInst (:tuple(number, string)) %1: environment, [%VS6.t]: tuple(number, string)
// CHECK-NEXT:  %6 = PrLoadInst (:number) %5: tuple(number, string), 0: uint31, "0": string
// CHECK-NEXT:  %7 = PrLoadInst (:string) %5: tuple(number, string), 1: uint31, "1": string
// CHECK-NEXT:  %8 = LoadFrameInst (:function(() => tuple())) %0: environment, [%VS1.mk]: function(() => tuple())
// CHECK-NEXT:  %9 = CallInst [njsf] (:tuple()) %8: function(() => tuple()), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %10 = CallInst [njsf] (:undefined) %4: function((number, string) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: number, %7: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
