/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Don't inline recursive functions.

'use strict';
(function main() {
  function f() {
    return f();
  }
});

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %main(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %0: untypedFunction
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [f: untypedFunction]

// CHECK:function main(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.f]: untypedFunction
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f(): any [allCallsitesKnownInStrictMode,noReturn]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.f]: untypedFunction
// CHECK-NEXT:  %2 = CallInst (:any) %1: untypedFunction, %f(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: uint31
// CHECK-NEXT:       UnreachableInst
// CHECK-NEXT:function_end
