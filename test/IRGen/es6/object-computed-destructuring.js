/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

var {['a']: b} = x;

var {['a']: b, ...rest} = x;

var {[foo()]: b, c: d, ...rest} = x;

var {} = x;

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "b": string
// CHECK-NEXT:       DeclareGlobalVarInst "rest": string
// CHECK-NEXT:       DeclareGlobalVarInst "d": string
// CHECK-NEXT:  %4 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %4: any
// CHECK-NEXT:  %6 = TryLoadGlobalPropertyInst (:any) globalObject: object, "x": string
// CHECK-NEXT:  %7 = LoadPropertyInst (:any) %6: any, "a": string
// CHECK-NEXT:       StorePropertyLooseInst %7: any, globalObject: object, "b": string
// CHECK-NEXT:  %9 = TryLoadGlobalPropertyInst (:any) globalObject: object, "x": string
// CHECK-NEXT:  %10 = LoadPropertyInst (:any) %9: any, "a": string
// CHECK-NEXT:        StorePropertyLooseInst %10: any, globalObject: object, "b": string
// CHECK-NEXT:  %12 = AllocObjectLiteralInst (:object) null: null
// CHECK-NEXT:        DefineOwnPropertyInst 0: number, %12: object, "a": string, true: boolean
// CHECK-NEXT:  %14 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %15 = CallBuiltinInst (:any) [HermesBuiltin.copyDataProperties]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %14: object, %9: any, %12: object
// CHECK-NEXT:        StorePropertyLooseInst %15: any, globalObject: object, "rest": string
// CHECK-NEXT:  %17 = TryLoadGlobalPropertyInst (:any) globalObject: object, "x": string
// CHECK-NEXT:  %18 = BinaryEqualInst (:any) %17: any, null: null
// CHECK-NEXT:        CondBranchInst %18: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Cannot destructure 'undefined' or 'null'.": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %21 = TryLoadGlobalPropertyInst (:any) globalObject: object, "foo": string
// CHECK-NEXT:  %22 = CallInst (:any) %21: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %23 = LoadPropertyInst (:any) %17: any, %22: any
// CHECK-NEXT:        StorePropertyLooseInst %23: any, globalObject: object, "b": string
// CHECK-NEXT:  %25 = LoadPropertyInst (:any) %17: any, "c": string
// CHECK-NEXT:        StorePropertyLooseInst %25: any, globalObject: object, "d": string
// CHECK-NEXT:  %27 = AllocObjectLiteralInst (:object) null: null
// CHECK-NEXT:        DefineOwnPropertyInst 0: number, %27: object, "c": string, true: boolean
// CHECK-NEXT:        StorePropertyLooseInst 0: number, %27: object, %22: any
// CHECK-NEXT:  %30 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %31 = CallBuiltinInst (:any) [HermesBuiltin.copyDataProperties]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %30: object, %17: any, %27: object
// CHECK-NEXT:        StorePropertyLooseInst %31: any, globalObject: object, "rest": string
// CHECK-NEXT:  %33 = TryLoadGlobalPropertyInst (:any) globalObject: object, "x": string
// CHECK-NEXT:  %34 = BinaryEqualInst (:any) %33: any, null: null
// CHECK-NEXT:        CondBranchInst %34: any, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Cannot destructure 'undefined' or 'null'.": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %37 = LoadStackInst (:any) %4: any
// CHECK-NEXT:        ReturnInst %37: any
// CHECK-NEXT:function_end
