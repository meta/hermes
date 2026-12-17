/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc %s -dump-ir | %FileCheckOrRegen --match-full-lines %s

// Check that we don't replace GetConstructedObjectInst with a
// value which does not also have an object type.
//
// IRVerifier error: StoreFrameInst: Value type mismatch in function

function main() {
  var x = null;
  function y() {}
  return function value() {
    return x || (x = new y());
  };
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "main": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %main(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %1: untypedFunction, globalObject: object, "main": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [x: null|object, y: untypedFunction]

// CHECK:function main(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %y(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.y]: untypedFunction
// CHECK-NEXT:       StoreFrameInst %0: environment, null: null, [%VS0.x]: null|object
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %value(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %4: untypedFunction
// CHECK-NEXT:function_end

// CHECK:function y(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function value(): null|object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:null|object) %0: environment, [%VS0.x]: null|object
// CHECK-NEXT:       CondBranchInst %1: null|object, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.y]: untypedFunction
// CHECK-NEXT:  %4 = LoadPropertyInst (:any) %3: untypedFunction, "prototype": string
// CHECK-NEXT:  %5 = AllocObjectLiteralInst (:object) %4: any
// CHECK-NEXT:       StoreFrameInst %0: environment, %5: object, [%VS0.x]: null|object
// CHECK-NEXT:       BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %8 = PhiInst (:null|object) %1: null|object, %BB0, %5: object, %BB1
// CHECK-NEXT:       ReturnInst %8: null|object
// CHECK-NEXT:function_end
