/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -dump-ir %s     -O | %FileCheckOrRegen %s --match-full-lines

// Make sure we can remove all trampolines from our code.
function test_one(x,y,z) {
  if (x < y) {
    return x;
  } else {
    if (y > 0) {}
  }
}

function test_catch_region(x,y,z) {
  try { } catch (e) { }
}

function test_cond_branch(x, y) {
  if (true) {
    return x;
  } else {
    return y;
  }
}

function test_merge_blocks(x, y) {
  x + y
  if (true) {}
  x + y
  if (true) {}
  x + y
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "test_one": string
// CHECK-NEXT:       DeclareGlobalVarInst "test_catch_region": string
// CHECK-NEXT:       DeclareGlobalVarInst "test_cond_branch": string
// CHECK-NEXT:       DeclareGlobalVarInst "test_merge_blocks": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_one(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "test_one": string
// CHECK-NEXT:  %6 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_catch_region(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %6: untypedFunction, globalObject: object, "test_catch_region": string
// CHECK-NEXT:  %8 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_cond_branch(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %8: untypedFunction, globalObject: object, "test_cond_branch": string
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_merge_blocks(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %10: untypedFunction, globalObject: object, "test_merge_blocks": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test_one(x: any, y: any, z: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = BinaryLessThanInst (:boolean) %0: any, %1: any
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       ReturnInst %0: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %5 = BinaryGreaterThanInst (:boolean) %1: any, 0: number
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test_catch_region(x: any, y: any, z: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       TryStartInst %BB1, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %1 = CatchInst (:any)
// CHECK-NEXT:       BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:%BB3:
// CHECK-NEXT:       TryEndInst %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function test_cond_branch(x: any, y: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       ReturnInst %0: any
// CHECK-NEXT:function_end

// CHECK:function test_merge_blocks(x: any, y: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = BinaryAddInst (:string|number|bigint) %0: any, %1: any
// CHECK-NEXT:  %3 = BinaryAddInst (:string|number|bigint) %0: any, %1: any
// CHECK-NEXT:  %4 = BinaryAddInst (:string|number|bigint) %0: any, %1: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
