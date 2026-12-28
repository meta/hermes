/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -Werror -O0 -typed -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

'use strict';

function takesFn(cb: (x: number) => string): void {
  cb(1);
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

// CHECK:scope %VS1 [exports: any, takesFn: function((function((number) => string)) => undefined)]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((function((number) => string)) => undefined)) %1: environment, %VS1: any, %takesFn(): functionCode((function((number) => string)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((function((number) => string)) => undefined), [%VS1.takesFn]: function((function((number) => string)) => undefined)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [cb: function((number) => string)]

// CHECK:function takesFn(cb: function((number) => string)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:function((number) => string)) %cb: function((number) => string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: function((number) => string), [%VS2.cb]: function((number) => string)
// CHECK-NEXT:  %4 = LoadFrameInst (:function((number) => string)) %1: environment, [%VS2.cb]: function((number) => string)
// CHECK-NEXT:  %5 = CallInst [njsf] (:string) %4: function((number) => string), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: uint31
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
