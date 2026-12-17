/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -strict -O0 -target=HBC -dump-lir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermes -strict -O -target=HBC -dump-lir %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHKOPT %s

var a = 5;
a;

function bar(a) {
  return a;
}

function foo(a) {
  var b = bar(a);
  return b;
}

function daa(a) {
  var b = a + 1;
  function daa_capture() {
    return b;
  }
  return daa_capture;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "a": string
// CHECK-NEXT:       DeclareGlobalVarInst "bar": string
// CHECK-NEXT:       DeclareGlobalVarInst "foo": string
// CHECK-NEXT:       DeclareGlobalVarInst "daa": string
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %bar(): functionCode(untyped)
// CHECK-NEXT:  %6 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:       StorePropertyStrictInst %5: untypedFunction, %6: object, "bar": string
// CHECK-NEXT:  %8 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %foo(): functionCode(untyped)
// CHECK-NEXT:  %9 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:        StorePropertyStrictInst %8: untypedFunction, %9: object, "foo": string
// CHECK-NEXT:  %11 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %daa(): functionCode(untyped)
// CHECK-NEXT:  %12 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:        StorePropertyStrictInst %11: untypedFunction, %12: object, "daa": string
// CHECK-NEXT:  %14 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:  %15 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:        StoreStackInst %15: undefined, %14: any
// CHECK-NEXT:  %17 = LIRLoadConstInst (:number) 5: number
// CHECK-NEXT:  %18 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:        StorePropertyStrictInst %17: number, %18: object, "a": string
// CHECK-NEXT:  %20 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  %21 = LoadPropertyInst (:any) %20: object, "a": string
// CHECK-NEXT:        StoreStackInst %21: any, %14: any
// CHECK-NEXT:  %23 = LoadStackInst (:any) %14: any
// CHECK-NEXT:        ReturnInst %23: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [a: any]

// CHECK:function bar(a: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.a]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS1.a]: any
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [a: any, b: any]

// CHECK:function foo(a: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS2.a]: any
// CHECK-NEXT:  %4 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: undefined, [%VS2.b]: any
// CHECK-NEXT:  %6 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  %7 = LoadPropertyInst (:any) %6: object, "bar": string
// CHECK-NEXT:  %8 = LoadFrameInst (:any) %1: environment, [%VS2.a]: any
// CHECK-NEXT:  %9 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  %10 = HBCCallNInst (:any) %7: any, empty: any, false: boolean, empty: any, undefined: undefined, %9: undefined, %8: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: any, [%VS2.b]: any
// CHECK-NEXT:  %12 = LoadFrameInst (:any) %1: environment, [%VS2.b]: any
// CHECK-NEXT:        ReturnInst %12: any
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [a: any, b: any, daa_capture: any]

// CHECK:function daa(a: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS3.a]: any
// CHECK-NEXT:  %4 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: undefined, [%VS3.b]: any
// CHECK-NEXT:  %6 = CreateFunctionInst (:untypedFunction) %1: environment, %VS3: any, %daa_capture(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: untypedFunction, [%VS3.daa_capture]: any
// CHECK-NEXT:  %8 = LoadFrameInst (:any) %1: environment, [%VS3.a]: any
// CHECK-NEXT:  %9 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  %10 = BinaryAddInst (:any) %8: any, %9: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: any, [%VS3.b]: any
// CHECK-NEXT:  %12 = LoadFrameInst (:any) %1: environment, [%VS3.daa_capture]: any
// CHECK-NEXT:        ReturnInst %12: any
// CHECK-NEXT:function_end

// CHECK:scope %VS4 []

// CHECK:function daa_capture(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS3: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:any) %0: environment, [%VS3.b]: any
// CHECK-NEXT:       ReturnInst %2: any
// CHECK-NEXT:function_end

// CHKOPT:function global(): any
// CHKOPT-NEXT:%BB0:
// CHKOPT-NEXT:       DeclareGlobalVarInst "a": string
// CHKOPT-NEXT:       DeclareGlobalVarInst "bar": string
// CHKOPT-NEXT:       DeclareGlobalVarInst "foo": string
// CHKOPT-NEXT:       DeclareGlobalVarInst "daa": string
// CHKOPT-NEXT:  %4 = LIRGetGlobalObjectInst (:object)
// CHKOPT-NEXT:  %5 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKOPT-NEXT:  %6 = CreateFunctionInst (:untypedFunction) %5: undefined, empty: any, %bar(): functionCode(untyped)
// CHKOPT-NEXT:       StorePropertyStrictInst %6: untypedFunction, %4: object, "bar": string
// CHKOPT-NEXT:  %8 = CreateFunctionInst (:untypedFunction) %5: undefined, empty: any, %foo(): functionCode(untyped)
// CHKOPT-NEXT:       StorePropertyStrictInst %8: untypedFunction, %4: object, "foo": string
// CHKOPT-NEXT:  %10 = CreateFunctionInst (:untypedFunction) %5: undefined, empty: any, %daa(): functionCode(untyped)
// CHKOPT-NEXT:        StorePropertyStrictInst %10: untypedFunction, %4: object, "daa": string
// CHKOPT-NEXT:  %12 = LIRLoadConstInst (:number) 5: number
// CHKOPT-NEXT:        StorePropertyStrictInst %12: number, %4: object, "a": string
// CHKOPT-NEXT:  %14 = LoadPropertyInst (:any) %4: object, "a": string
// CHKOPT-NEXT:        ReturnInst %14: any
// CHKOPT-NEXT:function_end

// CHKOPT:function bar(a: any): any
// CHKOPT-NEXT:%BB0:
// CHKOPT-NEXT:  %0 = LoadParamInst (:any) %a: any
// CHKOPT-NEXT:       ReturnInst %0: any
// CHKOPT-NEXT:function_end

// CHKOPT:function foo(a: any): any
// CHKOPT-NEXT:%BB0:
// CHKOPT-NEXT:  %0 = LIRGetGlobalObjectInst (:object)
// CHKOPT-NEXT:  %1 = LoadPropertyInst (:any) %0: object, "bar": string
// CHKOPT-NEXT:  %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKOPT-NEXT:  %3 = LoadParamInst (:any) %a: any
// CHKOPT-NEXT:  %4 = HBCCallNInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, %2: undefined, %3: any
// CHKOPT-NEXT:       ReturnInst %4: any
// CHKOPT-NEXT:function_end

// CHKOPT:scope %VS0 [b: undefined|string|number]

// CHKOPT:function daa(a: any): untypedFunction
// CHKOPT-NEXT:%BB0:
// CHKOPT-NEXT:  %0 = HBCCreateFunctionEnvironmentInst (:environment) %VS0: any, %parentScope: environment
// CHKOPT-NEXT:  %1 = LIRLoadConstInst (:number) 1: number
// CHKOPT-NEXT:  %2 = LoadParamInst (:any) %a: any
// CHKOPT-NEXT:  %3 = BinaryAddInst (:string|number) %2: any, %1: number
// CHKOPT-NEXT:       StoreFrameInst %0: environment, %3: string|number, [%VS0.b]: undefined|string|number
// CHKOPT-NEXT:  %5 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %daa_capture(): functionCode(untyped)
// CHKOPT-NEXT:       ReturnInst %5: untypedFunction
// CHKOPT-NEXT:function_end

// CHKOPT:function daa_capture(): undefined|string|number
// CHKOPT-NEXT:%BB0:
// CHKOPT-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHKOPT-NEXT:  %1 = LoadFrameInst (:undefined|string|number) %0: environment, [%VS0.b]: undefined|string|number
// CHKOPT-NEXT:       ReturnInst %1: undefined|string|number
// CHKOPT-NEXT:function_end
