/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// The tag is evaluated like the callee of a call, before the substitutions.

var superExpr = {
  dot(x) {
    return super.func`hello ${x}`;
  },
  computed(x, y) {
    return super[x]`hello ${y}`;
  },
};

function optionalExpr(x) {
  return (x?.func)`hello`;
}

class PrivateNames {
  #func() {}
  privateName() {
    return this.#func`hello`;
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [PrivateNames: any, ?obj: object, PrivateNames#1: any, #func: object, ?instance_brand_PrivateNames: privateName, ?PrivateNames.prototype: object, ?PrivateNames: object, <instElemInitFunc:PrivateNames>: object]

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "superExpr": string
// CHECK-NEXT:       DeclareGlobalVarInst "optionalExpr": string
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.PrivateNames]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %optionalExpr(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "optionalExpr": string
// CHECK-NEXT:  %6 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %6: any
// CHECK-NEXT:  %8 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       StoreFrameInst %0: environment, %8: object, [%VS0.?obj]: object
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %dot(): functionCode(untyped)
// CHECK-NEXT:        DefineOwnPropertyInst %10: untypedFunction, %8: object, "dot": string, true: boolean
// CHECK-NEXT:  %12 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %computed(): functionCode(untyped)
// CHECK-NEXT:        DefineOwnPropertyInst %12: untypedFunction, %8: object, "computed": string, true: boolean
// CHECK-NEXT:        StorePropertyLooseInst %8: object, globalObject: object, "superExpr": string
// CHECK-NEXT:        StoreFrameInst %0: environment, undefined: undefined, [%VS0.PrivateNames#1]: any
// CHECK-NEXT:  %16 = CreatePrivateNameInst (:privateName) "PrivateNames": string
// CHECK-NEXT:        StoreFrameInst %0: environment, %16: privateName, [%VS0.?instance_brand_PrivateNames]: privateName
// CHECK-NEXT:  %18 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %<instance_members_initializer:PrivateNames>(): functionCode(untyped)
// CHECK-NEXT:        StoreFrameInst %0: environment, %18: untypedFunction, [%VS0.<instElemInitFunc:PrivateNames>]: object
// CHECK-NEXT:  %20 = AllocStackInst (:object) $?anon_1_clsPrototype: any
// CHECK-NEXT:  %21 = CreateClassInst (:untypedFunction) %0: environment, %VS0: any, %PrivateNames(): functionCode(untyped), empty: any, %20: object
// CHECK-NEXT:  %22 = LoadStackInst (:object) %20: object
// CHECK-NEXT:  %23 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %#func(): functionCode(untyped)
// CHECK-NEXT:        StoreFrameInst %0: environment, %23: untypedFunction, [%VS0.#func]: object
// CHECK-NEXT:  %25 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %privateName(): functionCode(untyped)
// CHECK-NEXT:        DefineOwnPropertyInst %25: untypedFunction, %22: object, "privateName": string, false: boolean
// CHECK-NEXT:        StoreFrameInst %0: environment, %21: untypedFunction, [%VS0.PrivateNames#1]: any
// CHECK-NEXT:        StoreFrameInst %0: environment, %21: untypedFunction, [%VS0.?PrivateNames]: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %22: object, [%VS0.?PrivateNames.prototype]: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %21: untypedFunction, [%VS0.PrivateNames]: any
// CHECK-NEXT:  %31 = LoadStackInst (:any) %6: any
// CHECK-NEXT:        ReturnInst %31: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [x: any]

// CHECK:function optionalExpr(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.x]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS1.x]: any
// CHECK-NEXT:  %5 = BinaryEqualInst (:any) %4: any, null: null
// CHECK-NEXT:       CondBranchInst %5: any, %BB2, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %7 = PhiInst (:any) undefined: undefined, %BB2, %13: any, %BB3
// CHECK-NEXT:  %8 = PhiInst (:any) undefined: undefined, %BB2, %4: any, %BB3
// CHECK-NEXT:  %9 = GetTemplateObjectInst (:any) 0: uint31, true: boolean, "hello": string
// CHECK-NEXT:  %10 = CallInst (:any) %7: any, empty: any, false: boolean, empty: any, undefined: undefined, %8: any, %9: any
// CHECK-NEXT:        ReturnInst %10: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %13 = LoadPropertyInst (:any) %4: any, "func": string
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [x: any]

// CHECK:method dot(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS2: any, %2: environment
// CHECK-NEXT:  %4 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %4: any, [%VS2.x]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:object) %2: environment, [%VS0.?obj]: object
// CHECK-NEXT:  %7 = LoadParentNoTrapsInst (:null|object) %6: object
// CHECK-NEXT:  %8 = LoadPropertyWithReceiverInst (:any) %7: null|object, "func": string, %1: object
// CHECK-NEXT:  %9 = GetTemplateObjectInst (:any) 1: uint31, true: boolean, "hello ": string, "": string
// CHECK-NEXT:  %10 = LoadFrameInst (:any) %3: environment, [%VS2.x]: any
// CHECK-NEXT:  %11 = CallInst (:any) %8: any, empty: any, false: boolean, empty: any, undefined: undefined, %1: object, %9: any, %10: any
// CHECK-NEXT:        ReturnInst %11: any
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [x: any, y: any]

// CHECK:method computed(x: any, y: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = CreateScopeInst (:environment) %VS3: any, %2: environment
// CHECK-NEXT:  %4 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %4: any, [%VS3.x]: any
// CHECK-NEXT:  %6 = LoadParamInst (:any) %y: any
// CHECK-NEXT:       StoreFrameInst %3: environment, %6: any, [%VS3.y]: any
// CHECK-NEXT:  %8 = LoadFrameInst (:any) %3: environment, [%VS3.x]: any
// CHECK-NEXT:  %9 = LoadFrameInst (:object) %2: environment, [%VS0.?obj]: object
// CHECK-NEXT:  %10 = LoadParentNoTrapsInst (:null|object) %9: object
// CHECK-NEXT:  %11 = LoadPropertyWithReceiverInst (:any) %10: null|object, %8: any, %1: object
// CHECK-NEXT:  %12 = GetTemplateObjectInst (:any) 2: uint31, true: boolean, "hello ": string, "": string
// CHECK-NEXT:  %13 = LoadFrameInst (:any) %3: environment, [%VS3.y]: any
// CHECK-NEXT:  %14 = CallInst (:any) %11: any, empty: any, false: boolean, empty: any, undefined: undefined, %1: object, %12: any, %13: any
// CHECK-NEXT:        ReturnInst %14: any
// CHECK-NEXT:function_end

// CHECK:scope %VS4 []

// CHECK:function <instance_members_initializer:PrivateNames>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS4: any, %1: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:privateName) %1: environment, [%VS0.?instance_brand_PrivateNames]: privateName
// CHECK-NEXT:  %4 = BinaryPrivateInInst (:any) %3: privateName, %0: any
// CHECK-NEXT:       CondBranchInst %4: any, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       AddOwnPrivateFieldInst undefined: undefined, %0: any, %3: privateName
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ThrowTypeErrorInst "Cannot initialize private field twice.": string
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [this: object]

// CHECK:base constructor PrivateNames(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %3 = LoadPropertyInst (:any) %2: object, "prototype": string
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) %3: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: object, [%VS5.this]: object
// CHECK-NEXT:  %6 = LoadFrameInst (:object) %0: environment, [%VS0.<instElemInitFunc:PrivateNames>]: object
// CHECK-NEXT:  %7 = LoadFrameInst (:object) %1: environment, [%VS5.this]: object
// CHECK-NEXT:  %8 = CallInst (:undefined) %6: object, empty: any, true: boolean, empty: any, undefined: undefined, %7: object
// CHECK-NEXT:  %9 = LoadFrameInst (:object) %1: environment, [%VS5.this]: object
// CHECK-NEXT:        ReturnInst %9: object
// CHECK-NEXT:function_end

// CHECK:scope %VS6 []

// CHECK:method #func(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS7 []

// CHECK:method privateName(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS7: any, %1: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:privateName) %1: environment, [%VS0.?instance_brand_PrivateNames]: privateName
// CHECK-NEXT:       PrivateBrandCheckInst %0: any, %3: privateName
// CHECK-NEXT:  %5 = LoadFrameInst (:object) %1: environment, [%VS0.#func]: object
// CHECK-NEXT:  %6 = GetTemplateObjectInst (:any) 3: uint31, true: boolean, "hello": string
// CHECK-NEXT:  %7 = CallInst (:any) %5: object, empty: any, false: boolean, empty: any, undefined: undefined, %0: any, %6: any
// CHECK-NEXT:       ReturnInst %7: any
// CHECK-NEXT:function_end
