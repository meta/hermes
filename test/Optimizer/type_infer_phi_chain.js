/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -O -fno-inline -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

// Every variable gets its value from the next one, so the types of the last one
// have to pass through a chain of phis to reach the first one. All of the phis
// must get both types.

'use strict';

function chain(a, n) {
  var v5 = 0, v4 = 0, v3 = 0, v2 = 0, v1 = 0, v0 = 0;
  for (var i = 0; i < n; ++i) {
    v0 = v1;
    v1 = v2;
    v2 = v3;
    v3 = v4;
    v4 = v5;
    v5 = a[i] ? 'x' : 1;
  }
  return [v0, v1, v2, v3, v4, v5];
}

// The phis of the nested loops use each other. A type that enters the innermost
// one must reach all of them, and nothing else may be added.
function nested(a, n) {
  var x = 0, y = true;
  for (var i = 0; i < n; ++i) {
    for (var j = 0; j < n; ++j) {
      for (var k = 0; k < n; ++k) {
        if (a[k])
          x = null;
      }
      if (a[j])
        y = x;
    }
  }
  return [x, y];
}

print(chain([1, 0], 9), nested([1, 0], 2));

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "chain": string
// CHECK-NEXT:       DeclareGlobalVarInst "nested": string
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %chain(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %2: untypedFunction, globalObject: object, "chain": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %nested(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %4: untypedFunction, globalObject: object, "nested": string
// CHECK-NEXT:  %6 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %7 = LoadPropertyInst (:any) globalObject: object, "chain": string
// CHECK-NEXT:  %8 = AllocArrayInst (:object) 2: uint31, 1: uint31, 0: uint31
// CHECK-NEXT:  %9 = CallInst (:any) %7: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %8: object, 9: uint31
// CHECK-NEXT:  %10 = LoadPropertyInst (:any) globalObject: object, "nested": string
// CHECK-NEXT:  %11 = AllocArrayInst (:object) 2: uint31, 1: uint31, 0: uint31
// CHECK-NEXT:  %12 = CallInst (:any) %10: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %11: object, 2: uint31
// CHECK-NEXT:  %13 = CallInst (:any) %6: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %9: any, %12: any
// CHECK-NEXT:        ReturnInst %13: any
// CHECK-NEXT:function_end

// CHECK:function chain(a: any, n: any): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %a: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  %2 = BinaryLessThanInst (:boolean) 0: uint31, %1: any
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:number) 0: uint31, %BB0, %28: number, %BB4
// CHECK-NEXT:  %5 = PhiInst (:string|uint31) 0: uint31, %BB0, %6: string|uint31, %BB4
// CHECK-NEXT:  %6 = PhiInst (:string|uint31) 0: uint31, %BB0, %7: string|uint31, %BB4
// CHECK-NEXT:  %7 = PhiInst (:string|uint31) 0: uint31, %BB0, %8: string|uint31, %BB4
// CHECK-NEXT:  %8 = PhiInst (:string|uint31) 0: uint31, %BB0, %9: string|uint31, %BB4
// CHECK-NEXT:  %9 = PhiInst (:string|uint31) 0: uint31, %BB0, %27: string|uint31, %BB4
// CHECK-NEXT:  %10 = LoadPropertyInst (:any) %0: any, %4: number
// CHECK-NEXT:        CondBranchInst %10: any, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %12 = PhiInst (:string|uint31) 0: uint31, %BB0, %5: string|uint31, %BB4
// CHECK-NEXT:  %13 = PhiInst (:string|uint31) 0: uint31, %BB0, %6: string|uint31, %BB4
// CHECK-NEXT:  %14 = PhiInst (:string|uint31) 0: uint31, %BB0, %7: string|uint31, %BB4
// CHECK-NEXT:  %15 = PhiInst (:string|uint31) 0: uint31, %BB0, %8: string|uint31, %BB4
// CHECK-NEXT:  %16 = PhiInst (:string|uint31) 0: uint31, %BB0, %9: string|uint31, %BB4
// CHECK-NEXT:  %17 = PhiInst (:string|uint31) 0: uint31, %BB0, %27: string|uint31, %BB4
// CHECK-NEXT:  %18 = AllocArrayInst (:object) 6: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %12: string|uint31, %18: object, 0: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %13: string|uint31, %18: object, 1: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %14: string|uint31, %18: object, 2: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %15: string|uint31, %18: object, 3: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %16: string|uint31, %18: object, 4: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %17: string|uint31, %18: object, 5: uint31
// CHECK-NEXT:        ReturnInst %18: object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %27 = PhiInst (:string|uint31) "x": string, %BB3, 1: uint31, %BB1
// CHECK-NEXT:  %28 = FAddInst (:number) %4: number, 1: uint31
// CHECK-NEXT:  %29 = BinaryLessThanInst (:boolean) %28: number, %1: any
// CHECK-NEXT:        CondBranchInst %29: boolean, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function nested(a: any, n: any): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %a: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  %2 = BinaryLessThanInst (:boolean) 0: uint31, %1: any
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:number) 0: uint31, %BB0, %17: number, %BB3
// CHECK-NEXT:  %5 = PhiInst (:null|boolean|uint31) true: boolean, %BB0, %15: null|boolean|uint31, %BB3
// CHECK-NEXT:  %6 = PhiInst (:null|uint31) 0: uint31, %BB0, %16: null|uint31, %BB3
// CHECK-NEXT:  %7 = BinaryLessThanInst (:boolean) 0: uint31, %1: any
// CHECK-NEXT:       CondBranchInst %7: boolean, %BB4, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %9 = PhiInst (:null|boolean|uint31) true: boolean, %BB0, %15: null|boolean|uint31, %BB3
// CHECK-NEXT:  %10 = PhiInst (:null|uint31) 0: uint31, %BB0, %16: null|uint31, %BB3
// CHECK-NEXT:  %11 = AllocArrayInst (:object) 2: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %10: null|uint31, %11: object, 0: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst %9: null|boolean|uint31, %11: object, 1: uint31
// CHECK-NEXT:        ReturnInst %11: object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %15 = PhiInst (:null|boolean|uint31) %5: null|boolean|uint31, %BB1, %25: null|boolean|uint31, %BB5
// CHECK-NEXT:  %16 = PhiInst (:null|uint31) %6: null|uint31, %BB1, %33: null|uint31, %BB5
// CHECK-NEXT:  %17 = FAddInst (:number) %4: number, 1: uint31
// CHECK-NEXT:  %18 = BinaryLessThanInst (:boolean) %17: number, %1: any
// CHECK-NEXT:        CondBranchInst %18: boolean, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %20 = PhiInst (:number) 0: uint31, %BB1, %26: number, %BB5
// CHECK-NEXT:  %21 = PhiInst (:null|boolean|uint31) %5: null|boolean|uint31, %BB1, %25: null|boolean|uint31, %BB5
// CHECK-NEXT:  %22 = PhiInst (:null|uint31) %6: null|uint31, %BB1, %33: null|uint31, %BB5
// CHECK-NEXT:  %23 = BinaryLessThanInst (:boolean) 0: uint31, %1: any
// CHECK-NEXT:        CondBranchInst %23: boolean, %BB6, %BB7
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %25 = PhiInst (:null|boolean|uint31) %33: null|uint31, %BB10, %21: null|boolean|uint31, %BB7
// CHECK-NEXT:  %26 = FAddInst (:number) %20: number, 1: uint31
// CHECK-NEXT:  %27 = BinaryLessThanInst (:boolean) %26: number, %1: any
// CHECK-NEXT:        CondBranchInst %27: boolean, %BB4, %BB3
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %29 = PhiInst (:number) 0: uint31, %BB4, %37: number, %BB8
// CHECK-NEXT:  %30 = PhiInst (:null|uint31) %22: null|uint31, %BB4, %36: null|uint31, %BB8
// CHECK-NEXT:  %31 = LoadPropertyInst (:any) %0: any, %29: number
// CHECK-NEXT:        CondBranchInst %31: any, %BB9, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %33 = PhiInst (:null|uint31) %22: null|uint31, %BB4, %36: null|uint31, %BB8
// CHECK-NEXT:  %34 = LoadPropertyInst (:any) %0: any, %20: number
// CHECK-NEXT:        CondBranchInst %34: any, %BB10, %BB5
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %36 = PhiInst (:null|uint31) null: null, %BB9, %30: null|uint31, %BB6
// CHECK-NEXT:  %37 = FAddInst (:number) %29: number, 1: uint31
// CHECK-NEXT:  %38 = BinaryLessThanInst (:boolean) %37: number, %1: any
// CHECK-NEXT:        CondBranchInst %38: boolean, %BB6, %BB7
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB10:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:function_end
