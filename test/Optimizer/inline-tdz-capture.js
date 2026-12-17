/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir -Xenable-tdz %s | %FileCheckOrRegen --match-full-lines %s

(function (){
  function foo(){
    // x should be inlinable after the TDZ check, because we know the only other
    // possible value is the arrow function below.
    return x();
  }

  // foo escapes before the TDZ var x is initialized.
  globalThis.foo = foo;

  let x = () => 42;
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [x: empty|untypedFunction]

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       StoreFrameInst %0: environment, empty: empty, [%VS0.x]: empty|untypedFunction
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %foo(): functionCode(untyped)
// CHECK-NEXT:  %3 = TryLoadGlobalPropertyInst (:any) globalObject: object, "globalThis": string
// CHECK-NEXT:       StorePropertyLooseInst %2: untypedFunction, %3: any, "foo": string
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %x(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %5: untypedFunction, [%VS0.x]: empty|untypedFunction
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function foo(): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:empty|untypedFunction) %0: environment, [%VS0.x]: empty|untypedFunction
// CHECK-NEXT:  %2 = ThrowIfInst (:untypedFunction) %1: empty|untypedFunction, type(empty)
// CHECK-NEXT:       ReturnInst 42: number
// CHECK-NEXT:function_end

// CHECK:arrow x(): number [allCallsitesKnownInStrictMode,unreachable]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       UnreachableInst
// CHECK-NEXT:function_end
