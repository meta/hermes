/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines

'use strict';
(function main() {
  // FunctionAnalysis was crashing because the users list was changing
  // as we iterated the users of a function to analyze callsites.
  function f1() {
    return f2(f1);
  }
  function f2(cb) {
    if (a) {
      return b ? 0 : cb();
    }
    return cb();
  }
  function f4() {
    f1();
  }
  function f5() {
    f1();
  }
  function f6() {
    f4();
  }
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [f1: untypedFunction]

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f1(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.f1]: untypedFunction
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f1(): uint31 [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.f1]: untypedFunction
// CHECK-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "a": string
// CHECK-NEXT:       CondBranchInst %2: any, %BB3, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:uint31) %6: uint31, %BB2, %12: uint31, %BB5
// CHECK-NEXT:       ReturnInst %4: uint31
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %6 = CallInst (:uint31) %1: untypedFunction, %f1(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: uint31
// CHECK-NEXT:       BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %8 = TryLoadGlobalPropertyInst (:any) globalObject: object, "b": string
// CHECK-NEXT:       CondBranchInst %8: any, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %10 = CallInst (:uint31) %1: untypedFunction, %f1(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: uint31
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %12 = PhiInst (:uint31) %10: uint31, %BB4, 0: uint31, %BB3
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:function_end
