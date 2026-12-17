/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -fno-inline -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines

'use strict';

// Function is threaded through multiple variables.
// Note that the call and env in 'bar' is correctly resolved.
function main() {
  var i = 0;
  var x = () => ++i;
  function foo() {
    var y = x;
    function bar() {
      var z = y;
      z();
    }
    return bar;
  }
  foo();
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "main": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %main(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %1: untypedFunction, globalObject: object, "main": string
// CHECK-NEXT:       ReturnInst "use strict": string
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [i: number, x: untypedFunction]

// CHECK:function main(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %foo(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, 0: number, [%VS0.i]: number
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %x(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %3: untypedFunction, [%VS0.x]: untypedFunction
// CHECK-NEXT:  %5 = CallInst (:untypedFunction) %1: untypedFunction, %foo(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: number
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [y: untypedFunction]

// CHECK:function foo(): untypedFunction [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %bar(): functionCode(untyped)
// CHECK-NEXT:  %3 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.x]: untypedFunction
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: untypedFunction, [%VS1.y]: untypedFunction
// CHECK-NEXT:       ReturnInst %2: untypedFunction
// CHECK-NEXT:function_end

// CHECK:arrow x(): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:number) %0: environment, [%VS0.i]: number
// CHECK-NEXT:  %2 = FAddInst (:number) %1: number, 1: number
// CHECK-NEXT:       StoreFrameInst %0: environment, %2: number, [%VS0.i]: number
// CHECK-NEXT:       ReturnInst %2: number
// CHECK-NEXT:function_end

// CHECK:function bar(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS1.y]: untypedFunction
// CHECK-NEXT:  %2 = ResolveScopeInst (:environment) %VS0: any, %VS1: any, %0: environment
// CHECK-NEXT:  %3 = CallInst (:number) %1: untypedFunction, %x(): functionCode(untyped), true: boolean, %2: environment, undefined: undefined, 0: number
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
